// BLE HID Consumer Control via T-vK ESP32 BLE Keyboard + NimBLE.
// Mac/iOS stability follows the working SecureKey recipe on this board:
// begin() once per boot, Apple connection params once per link, no GATT
// client reads on the host, no NimBLE deinit.

#include <Arduino.h>
#include <string.h>
#include <Preferences.h>
#include "config.h"
#include "debug.h"
#include "hid_interface.h"
#include "time_sync.h"

#define USE_NIMBLE
#include <BleKeyboard.h>
#include <NimBLEDevice.h>

static bool everStarted = false;
static bool started = false;
static bool wasConnected = false;
static bool userEnabled = true;
static bool wantAdvertising = true;
static bool connecting = false;
static bool tunedThisLink = false;
static uint32_t connectingSince = 0;
static uint16_t peerHandle = 0xFFFF;
static bool peerHandleValid = false;
static char peerName[32] = "";
static char peerAddr[24] = "";
static volatile bool peerNameNeedsLoad = false;
static portMUX_TYPE deferredMux = portMUX_INITIALIZER_UNLOCKED;
static char pendingTimeLine[40];
static bool pendingTimeLineReady = false;
static uint8_t hidQueue[16];
static uint8_t hidHead = 0, hidTail = 0;
static uint8_t hidActiveKind = 0;
static bool hidPulseActive = false, hidPulsePressed = false;
static uint32_t hidPulseDue = 0;

static void enqueueHid(uint8_t kind, int count = 1) {
  while (count-- > 0) {
    const uint8_t next = (uint8_t)((hidHead + 1) % 16);
    if (next == hidTail) break;
    hidQueue[hidHead] = kind;
    hidHead = next;
  }
}

static const MediaKeyReport &mediaReport(uint8_t kind) {
  switch (kind) {
    case 1: return KEY_MEDIA_VOLUME_UP;
    case 2: return KEY_MEDIA_VOLUME_DOWN;
    case 3: return KEY_MEDIA_MUTE;
    default: return KEY_MEDIA_PLAY_PAUSE;
  }
}

class VcKeyboard : public BleKeyboard {
public:
  VcKeyboard() : BleKeyboard(BLE_DEVICE_NAME, BLE_MANUFACTURER, 100) {}
  void onStarted(BLEServer *pServer) override;
  void onConnect(BLEServer *pServer) override;
  void onConnect(NimBLEServer *pServer, ble_gap_conn_desc *desc) override;
  void onDisconnect(BLEServer *pServer) override;
  void onAuthenticationComplete(ble_gap_conn_desc *desc) override;
};

static VcKeyboard *kb = nullptr;

class TimeCharCbs : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *chr) override {
    if (!chr) return;
    const std::string value = chr->getValue();
    if (value.empty()) return;
    portENTER_CRITICAL(&deferredMux);
    strncpy(pendingTimeLine, value.c_str(), sizeof(pendingTimeLine) - 1);
    pendingTimeLine[sizeof(pendingTimeLine) - 1] = 0;
    pendingTimeLineReady = true;
    portEXIT_CRITICAL(&deferredMux);
  }
};

static TimeCharCbs timeCharCbs;

static NimBLEServer *bleServer() {
  if (!NimBLEDevice::getInitialized()) return nullptr;
  return NimBLEDevice::getServer();
}

static NimBLEAdvertising *bleAdv() {
  if (!NimBLEDevice::getInitialized()) return nullptr;
  return NimBLEDevice::getAdvertising();
}

static void addrToKey(const char *addr, char *key, size_t keyLen) {
  size_t j = 0;
  for (size_t i = 0; addr[i] && j + 1 < keyLen; i++) {
    if (addr[i] != ':') key[j++] = addr[i];
  }
  key[j] = 0;
}

static void loadCachedPeerName() {
  peerName[0] = 0;
  if (!peerAddr[0]) return;
  char key[16];
  addrToKey(peerAddr, key, sizeof(key));
  Preferences prefs;
  prefs.begin("vc_ble", true);
  String stored = prefs.getString(key, "");
  prefs.end();
  if (stored.length() > 0) {
    strncpy(peerName, stored.c_str(), sizeof(peerName) - 1);
    peerName[sizeof(peerName) - 1] = 0;
  }
}

static void capturePeerFromDesc(ble_gap_conn_desc *desc) {
  if (!desc) return;
  peerHandle = desc->conn_handle;
  peerHandleValid = true;
  NimBLEAddress addr(desc->peer_ota_addr);
  strncpy(peerAddr, addr.toString().c_str(), sizeof(peerAddr) - 1);
  peerAddr[sizeof(peerAddr) - 1] = 0;
  peerNameNeedsLoad = true;
}

static void tuneAppleParamsOnce() {
  if (tunedThisLink || !peerHandleValid) return;
  NimBLEServer *srv = bleServer();
  if (!srv) return;
  // Apple Accessory Design Guidelines: 15–30 ms interval (max >= min+15),
  // latency 0, supervision timeout 5 s. Set once; Mac/iOS drop links that
  // spam parameter updates.
  srv->updateConnParams(peerHandle, 12, 24, 0, 500);
  tunedThisLink = true;
  DBG_PRINTLN("[BLE] Apple connection params");
}

void VcKeyboard::onStarted(BLEServer *pServer) {
  NimBLEDevice::setDeviceName(BLE_DEVICE_NAME);
  NimBLEDevice::setSecurityIOCap(0x03);          // BLE_HS_IO_NO_INPUT_OUTPUT
  NimBLEDevice::setSecurityInitKey(0x03);        // ENC | ID
  NimBLEDevice::setSecurityRespKey(0x03);
#ifdef ESP_PLATFORM
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
#endif
  NimBLEAdvertising *adv = pServer->getAdvertising();
  if (!adv) return;
  adv->setMinPreferred(0x0C);
  adv->setMaxPreferred(0x18);
  NimBLEAdvertisementData scan;
  scan.setName(BLE_DEVICE_NAME);
  adv->setScanResponse(true);
  adv->setScanResponseData(scan);

  NimBLEService *svc = pServer->createService(BLE_TIME_SERVICE_UUID);
  NimBLECharacteristic *chr = svc->createCharacteristic(
      BLE_TIME_CHAR_UUID,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  chr->setCallbacks(&timeCharCbs);
  svc->start();
}

void VcKeyboard::onConnect(BLEServer *pServer) {
  connecting = true;
  connectingSince = millis();
  tunedThisLink = false;
  BleKeyboard::onConnect(pServer);
  DBG_PRINTLN("[BLE] connecting");
}

void VcKeyboard::onConnect(NimBLEServer *pServer, ble_gap_conn_desc *desc) {
  (void)pServer;
  capturePeerFromDesc(desc);
}

void VcKeyboard::onDisconnect(BLEServer *pServer) {
  connecting = false;
  tunedThisLink = false;
  peerHandleValid = false;
  peerHandle = 0xFFFF;
  peerName[0] = 0;
  peerAddr[0] = 0;
  BleKeyboard::onDisconnect(pServer);
  if (!wantAdvertising) {
    NimBLEAdvertising *adv = bleAdv();
    if (adv) adv->stop();
  }
  DBG_PRINTLN("[BLE] disconnected");
}

void VcKeyboard::onAuthenticationComplete(ble_gap_conn_desc *desc) {
  connecting = false;
  capturePeerFromDesc(desc);
  tuneAppleParamsOnce();
  DBG_PRINTLN("[BLE] connected");
}

extern "C" void bleHidBegin(void) {
  userEnabled = true;
  wantAdvertising = true;

  if (!everStarted) {
    if (!kb) kb = new VcKeyboard();
    DBG_PRINT("[BLE] begin(), advertising as '%s'\n", BLE_DEVICE_NAME);
    kb->setDelay(7);
    kb->begin();
    everStarted = true;
    started = true;
    connecting = false;
    return;
  }

  if (!started) {
    NimBLEServer *srv = bleServer();
    if (srv) srv->advertiseOnDisconnect(true);
    NimBLEAdvertising *adv = bleAdv();
    if (adv) adv->start();
    started = true;
    DBG_PRINTLN("[BLE] advertising resumed");
  }
}

extern "C" int bleHidReady(void) {
  if (!started || !kb) return 0;
  const bool connected = kb->isConnected();
  if (connected != wasConnected) {
    if (!connecting) {
      DBG_PRINT("[BLE] %s\n", connected ? "connected" : "disconnected");
    }
    wasConnected = connected;
  }
  return connected ? 1 : 0;
}

extern "C" int bleHidStarted(void) {
  return (everStarted && started) ? 1 : 0;
}

extern "C" void bleHidVolumeSteps(int dir, int steps) {
  if (!started || !kb || !kb->isConnected() || steps <= 0) return;
  enqueueHid(dir > 0 ? 1 : 2, steps);
}

extern "C" void bleHidMute(void) {
  if (!started || !kb || !kb->isConnected()) return;
  enqueueHid(3);
}

extern "C" void bleHidPlayPause(void) {
  if (!started || !kb || !kb->isConnected()) return;
  enqueueHid(4);
}

extern "C" void bleHidSetEnabled(int on) {
  if (on) {
    DBG_PRINTLN("[BLE] enabled");
    bleHidBegin();
    return;
  }

  userEnabled = false;
  wantAdvertising = false;
  connecting = false;
  peerName[0] = 0;
  peerAddr[0] = 0;
  NimBLEServer *srv = bleServer();
  if (srv) {
    srv->advertiseOnDisconnect(false);
    if (peerHandleValid) srv->disconnect(peerHandle);
  }
  NimBLEAdvertising *adv = bleAdv();
  if (adv) adv->stop();
  if (NimBLEDevice::getInitialized()) NimBLEDevice::deleteAllBonds();
  peerHandleValid = false;
  started = false;
  wasConnected = false;
  DBG_PRINTLN("[BLE] disabled (bonds cleared — pair fresh on the Mac)");
}

extern "C" int bleHidEnabled(void) {
  return userEnabled ? 1 : 0;
}

extern "C" void bleHidStartAdvertising(void) {
  userEnabled = true;
  wantAdvertising = true;
  if (!everStarted) {
    bleHidBegin();
    return;
  }
  NimBLEServer *srv = bleServer();
  if (srv) srv->advertiseOnDisconnect(true);
  NimBLEAdvertising *adv = bleAdv();
  if (adv && kb && !kb->isConnected()) adv->start();
  started = true;
  DBG_PRINTLN("[BLE] pairing/advertising started");
}

extern "C" void bleHidStopAdvertising(void) {
  wantAdvertising = false;
  NimBLEServer *srv = bleServer();
  if (srv) srv->advertiseOnDisconnect(false);
  NimBLEAdvertising *adv = bleAdv();
  if (adv) adv->stop();
  DBG_PRINTLN("[BLE] pairing/advertising stopped");
}

extern "C" void bleHidDisconnect(void) {
  DBG_PRINTLN("[BLE] disconnect button pressed");
  wantAdvertising = false;
  connecting = false;
  NimBLEServer *srv = bleServer();
  if (srv) {
    srv->advertiseOnDisconnect(false);
    if (peerHandleValid) srv->disconnect(peerHandle);
  }
  NimBLEAdvertising *adv = bleAdv();
  if (adv) adv->stop();
  peerHandleValid = false;
}

extern "C" int bleHidAdvertising(void) {
  if (!started || !userEnabled) return 0;
  NimBLEAdvertising *adv = bleAdv();
  return (adv && adv->isAdvertising()) ? 1 : 0;
}

extern "C" int bleHidPeerAddress(char *out, int outLen) {
  if (!out || outLen <= 0) return 0;
  out[0] = 0;
  if (!peerAddr[0]) return 0;
  strncpy(out, peerAddr, (size_t)outLen - 1);
  out[outLen - 1] = 0;
  return 1;
}

extern "C" int bleHidPeerName(char *out, int outLen) {
  if (!out || outLen <= 0) return 0;
  out[0] = 0;
  if (!peerName[0]) return 0;
  strncpy(out, peerName, (size_t)outLen - 1);
  out[outLen - 1] = 0;
  return 1;
}

extern "C" int bleHidUiState(void) {
  if (!userEnabled) return 0;
  if (!started) return 0;
  if (connecting) return 4;
  if (kb && kb->isConnected()) return 3;
  if (bleHidAdvertising()) return 2;
  return 1;
}

extern "C" void bleHidTick(void) {
  char hostLine[sizeof(pendingTimeLine)] = "";
  bool haveHostLine = false;
  portENTER_CRITICAL(&deferredMux);
  if (pendingTimeLineReady) {
    strncpy(hostLine, pendingTimeLine, sizeof(hostLine) - 1);
    hostLine[sizeof(hostLine) - 1] = 0;
    pendingTimeLineReady = false;
    haveHostLine = true;
  }
  portEXIT_CRITICAL(&deferredMux);
  if (haveHostLine && timeSyncApplyHostLine(hostLine)) DBG_PRINTLN("[TIME] host via BLE");
  if (peerNameNeedsLoad) {
    peerNameNeedsLoad = false;
    loadCachedPeerName();
  }
  if (!started || !kb || !kb->isConnected()) {
    hidPulseActive = false;
    hidTail = hidHead;
    return;
  }
  const uint32_t now = millis();
  if (hidPulseActive) {
    if (now < hidPulseDue) return;
    if (hidPulsePressed) {
      kb->release(mediaReport(hidActiveKind));
      hidPulsePressed = false;
      hidPulseDue = now + BLE_HID_GAP_MS;
      return;
    }
    hidPulseActive = false;
  }
  if (hidTail != hidHead) {
    hidActiveKind = hidQueue[hidTail];
    hidTail = (uint8_t)((hidTail + 1) % 16);
    kb->press(mediaReport(hidActiveKind));
    hidPulsePressed = true;
    hidPulseActive = true;
    hidPulseDue = now + BLE_HID_HOLD_MS;
  }
  if (connecting && kb && kb->isConnected() &&
      (millis() - connectingSince) >= 1600) {
    connecting = false;
    tuneAppleParamsOnce();
  }
}
