// Standalone HID remote. Plug in USB or pair Bluetooth — no app on
// the computer. Consumer Control can change volume; it cannot read it.

#include "volume_controller.h"
#include "display_ui.h"
#include "hid_interface.h"
#include "config.h"
#include "debug.h"

static VolumeState gVol;
static ConnMode gConn = CONN_NONE;
static ConnMode gPending = CONN_NONE;
static uint32_t gPendingSince = 0;

static int8_t clampPct(int v) {
  if (v < LOCAL_VOLUME_MIN) return LOCAL_VOLUME_MIN;
  if (v > LOCAL_VOLUME_MAX) return LOCAL_VOLUME_MAX;
  return (int8_t)v;
}

void volumeInit() {
  gVol.percent = LOCAL_VOLUME_DEFAULT;
  gVol.muted = false;
  gVol.lastDelta = 0;
  gConn = CONN_NONE;
  gPending = CONN_NONE;
  DBG_PRINTLN("[VOL] standalone HID — no host software");
}

VolumeState volumeGet() {
  return gVol;
}

ConnMode volumeActiveConn() {
  return gConn;
}

const char *volumeConnLabel(ConnMode mode) {
  switch (mode) {
    case CONN_USB:  return "USB CONNECTED";
    case CONN_BLE:  return "BT CONNECTED";
    default:        return "NOT CONNECTED";
  }
}

void volumePollConnections() {
  ConnMode raw = CONN_NONE;
  if (usbHidReady()) raw = CONN_USB;
  else if (bleHidReady()) raw = CONN_BLE;

  if (raw != gPending) {
    gPending = raw;
    gPendingSince = millis();
  }

  // Ignore brief USB mount blips so the screen does not flash.
  if (raw != gConn && (millis() - gPendingSince) >= CONN_DEBOUNCE_MS) {
    DBG_PRINT("[CONN] %s -> %s\n", volumeConnLabel(gConn), volumeConnLabel(raw));
    gConn = raw;
    uiOnConnChanged(gConn);
  }
}

bool volumeTransportReady() {
  return gConn != CONN_NONE || usbHidReady() || bleHidReady();
}

static bool sendHidSteps(int8_t dir, uint8_t steps) {
  ConnMode via = gConn;
  if (via == CONN_NONE) {
    if (usbHidReady()) via = CONN_USB;
    else if (bleHidReady()) via = CONN_BLE;
  }
  if (via == CONN_NONE) return false;

  if (via == CONN_USB) usbHidVolumeSteps(dir, steps);
  else                 bleHidVolumeSteps(dir, steps);
  return true;
}

bool volumeApplySwipe(int8_t dir, uint8_t steps) {
  if (steps == 0) return false;

  if (!sendHidSteps(dir, steps)) {
    DBG_PRINTLN("[VOL] swipe ignored — not connected");
    gVol.lastDelta = 0;
    return false;
  }

  int deltaPct = (int)steps * LOCAL_VOLUME_STEP_PCT * (dir > 0 ? 1 : -1);
  gVol.percent = clampPct((int)gVol.percent + deltaPct);
  gVol.lastDelta = (int8_t)(dir > 0 ? steps : -(int8_t)steps);
  if (dir > 0 && gVol.percent > 0) gVol.muted = false;
  return true;
}

bool volumeToggleMute() {
  if (!volumeTransportReady()) {
    DBG_PRINTLN("[VOL] mute ignored — not connected");
    return false;
  }
  gVol.muted = !gVol.muted;
  if (usbHidReady() && (gConn == CONN_USB || gConn == CONN_NONE)) usbHidMute();
  else bleHidMute();
  return true;
}

bool volumePlayPause() {
  if (!volumeTransportReady()) {
    DBG_PRINTLN("[VOL] play/pause ignored — not connected");
    return false;
  }
  if (usbHidReady() && (gConn == CONN_USB || gConn == CONN_NONE)) usbHidPlayPause();
  else bleHidPlayPause();
  DBG_PRINTLN("[VOL] play/pause");
  return true;
}
