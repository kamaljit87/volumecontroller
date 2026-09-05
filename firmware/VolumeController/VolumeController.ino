/*
 * MaTouch Volume Controller
 * ----------------------------------------------------------------
 * Hardware : MaTouch ESP32-S3 AMOLED 1.8" FT3168 (MTEA18FT)
 * Display  : SH8601 368×448 QSPI, rotation 0
 * Touch    : FT3168 I2C 0x38 (FT6336-compatible registers)
 * USB      : native ESP32-S3 USB-C → TinyUSB HID Consumer Control
 * BLE      : NimBLE HID Consumer Control
 *
 * Swipe right / VOL+ button → volume up
 * Swipe left  / VOL- button → volume down
 * PLAY button / double-tap / User button → play / pause
 * MUTE button / long-press → mute
 *
 * Arduino IDE Tools (required):
 *   Board              ESP32S3 Dev Module
 *   PSRAM              OPI PSRAM
 *   Flash Size         16MB (128Mb)
 *   Partition Scheme   16M Flash (3MB APP / 9.9MB FATFS)
 *   USB Mode           USB-OTG (TinyUSB)
 *   USB CDC On Boot    Enabled
 *   Upload Mode        UART0 / Hardware CDC
 */

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_NeoPixel.h>
#include <Arduino_GFX_Library.h>

#include "usb_build_check.h"
#include "pin_config.h"
#include "config.h"
#include "debug.h"
#include "hid_interface.h"
#include "touch_handler.h"
#include "gesture_handler.h"
#include "volume_controller.h"
#include "display_ui.h"
#include "time_sync.h"

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);

Arduino_GFX *gfx = new Arduino_SH8601(
    bus, LCD_RST, 0 /* rotation */, false /* IPS */, LCD_WIDTH, LCD_HEIGHT);

Adafruit_NeoPixel led(RGB_LED_COUNT, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);

static uint32_t lastTouchPoll = 0;
static uint32_t lastConnPoll = 0;
static uint32_t cooldownUntil = 0;
static bool swipeConsumed = false;
static bool firedThisTouch = false;
static int16_t fireOriginX = 0;
static int16_t fireOriginY = 0;
static ConnMode ledMode = CONN_NONE;
static uint32_t lastTapMs = 0;
static int16_t lastTapX = 0;
static int16_t lastTapY = 0;
static uint32_t lastActivityMs = 0;

static void noteActivity() {
  lastActivityMs = millis();
  if (uiIsClock()) uiShowVolume();
}

static void ledShow(ConnMode mode) {
  if (mode == ledMode) return;
  ledMode = mode;
  if (mode == CONN_USB) led.setPixelColor(0, 0x001400);
  else if (mode == CONN_BLE) led.setPixelColor(0, 0x000018);
  else led.setPixelColor(0, 0);
  led.show();
}

static void centerBoot(const char *msg, uint16_t color) {
  gfx->fillScreen(BLACK);
  int16_t x1, y1;
  uint16_t w, h;
  gfx->setTextSize(2);
  gfx->setTextColor(color);
  gfx->getTextBounds(msg, 0, 0, &x1, &y1, &w, &h);
  gfx->setCursor((LCD_WIDTH - (int16_t)w) / 2, LCD_HEIGHT / 2 - 8);
  gfx->print(msg);
}

void setup() {
  Serial.begin(VC_SERIAL_BAUD);
  delay(200);
  DBG_PRINTLN("\n[MaTouch Volume Controller] starting");
  DBG_PRINTLN("[HW] MTEA18FT  SH8601 368x448  FT3168  native USB-C");

  led.begin();
  led.setBrightness(40);
  led.clear();
  led.show();

  pinMode(LCD_EN, OUTPUT);
  digitalWrite(LCD_EN, HIGH);
  delay(50);

  pinMode(USER_BTN_PIN, INPUT_PULLUP);

  if (!gfx->begin()) {
    DBG_PRINTLN("[DISPLAY] gfx->begin() FAILED");
    while (true) delay(1000);
  }
  gfx->Display_Brightness(DISPLAY_BRIGHTNESS);
  centerBoot("MaTouch Volume", 0x07FF);

  touchInit();
  volumeInit();

  usbHidBegin();
  bleHidBegin();
  delay(USB_HID_SAFETY_MS);

  timeSyncBegin();
  uiInit();
  volumePollConnections();
  ledShow(volumeActiveConn());
  lastActivityMs = millis();
  uiShowClock();
  DBG_PRINTLN("[READY] clock idle  |  tap for volume");
}

static void handleUserButton() {
  static bool stable = HIGH;
  static bool lastRaw = HIGH;
  static uint32_t lastChange = 0;

  bool raw = digitalRead(USER_BTN_PIN);
  if (raw != lastRaw) {
    lastRaw = raw;
    lastChange = millis();
  }
  if ((millis() - lastChange) > 30 && raw != stable) {
    stable = raw;
    if (stable == LOW && millis() >= cooldownUntil) {
      noteActivity();
      DBG_PRINTLN("[BTN] user button → play/pause");
      if (volumePlayPause()) uiOnPlayPause();
      cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
    }
  }
}

static void applySwipe(int8_t dir, uint8_t steps) {
  if (steps == 0 || millis() < cooldownUntil) return;
  if (volumeApplySwipe(dir, steps)) {
    uiOnVolumeChanged(dir > 0 ? (int8_t)steps : -(int8_t)steps);
    firedThisTouch = true;
    cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
  }
}

static void applyClockAdjust(int8_t dir, uint8_t steps) {
  if (steps == 0 || millis() < cooldownUntil) return;
  timeSyncAdjust((int32_t)dir * (int32_t)steps * 60);
  uiClockRefresh();
  firedThisTouch = true;
  cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
}

static void handleSettingsTap(UiButton btn) {
  if (btn == UI_BTN_NONE || millis() < cooldownUntil) return;
  cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
  lastActivityMs = millis();

  if (btn == UI_BTN_SET_BACK) {
    DBG_PRINTLN("[UI] returned to main screen");
    uiShowVolume();
    return;
  }

  if (btn == UI_BTN_SET_POWER) {
    if (bleHidEnabled()) {
      DBG_PRINTLN("[UI] Bluetooth disabled");
      bleHidSetEnabled(0);
    } else {
      DBG_PRINTLN("[UI] Bluetooth enabled");
      bleHidSetEnabled(1);
    }
    uiShowSettings();
    return;
  }

  if (btn != UI_BTN_SET_ACTION) return;
  const int st = bleHidUiState();
  if (st == 3) {
    bleHidDisconnect();
  } else if (st == 2) {
    bleHidStopAdvertising();
  } else if (st == 1) {
    bleHidStartAdvertising();
  }
  uiShowSettings();
}

static void handleTouchGestures() {
  const TouchGestureState &t = touchState();

  if (uiIsSettings()) {
    if (t.justStarted) {
      lastActivityMs = millis();
      swipeConsumed = false;
      firedThisTouch = false;
      return;
    }
    if (t.longPressFired) {
      swipeConsumed = true;
      return;
    }
    if (t.touching) return;
    if (!t.justEnded || swipeConsumed || firedThisTouch) return;
    GestureResult g = gestureEvaluateOnRelease(
        (int16_t)t.startX, (int16_t)t.startY,
        (int16_t)t.endX, (int16_t)t.endY);
    if (g.swipe) return;
    handleSettingsTap(uiHitTest((int16_t)t.endX, (int16_t)t.endY));
    return;
  }

  if (uiIsClock()) {
    if (t.justStarted) {
      swipeConsumed = false;
      firedThisTouch = false;
      fireOriginX = (int16_t)t.startX;
      fireOriginY = (int16_t)t.startY;
      return;
    }
    if (t.longPressFired) {
      swipeConsumed = true;
      return;
    }
    if (t.touching && !swipeConsumed) {
      GestureResult g = gestureEvaluateOnRelease(
          fireOriginX, fireOriginY,
          (int16_t)t.curX, (int16_t)t.curY);
      if (g.swipe && millis() >= cooldownUntil) {
        applyClockAdjust((int8_t)g.dir, g.steps);
        fireOriginX = (int16_t)t.curX;
        fireOriginY = (int16_t)t.curY;
      }
      return;
    }
    if (!t.justEnded || swipeConsumed || firedThisTouch) return;
    GestureResult g = gestureEvaluateOnRelease(
        (int16_t)t.startX, (int16_t)t.startY,
        (int16_t)t.endX, (int16_t)t.endY);
    if (g.swipe) {
      applyClockAdjust((int8_t)g.dir, g.steps);
      return;
    }
    noteActivity();
    return;
  }

  if (t.justStarted) {
    noteActivity();
    swipeConsumed = false;
    firedThisTouch = false;
    fireOriginX = (int16_t)t.startX;
    fireOriginY = (int16_t)t.startY;
  }

  if (t.longPressFired && millis() >= cooldownUntil) {
    swipeConsumed = true;
    if (volumeToggleMute()) uiOnMuteChanged();
    cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
    return;
  }

  if (t.touching && !swipeConsumed) {
    GestureResult g = gestureEvaluateOnRelease(
        fireOriginX, fireOriginY,
        (int16_t)t.curX, (int16_t)t.curY);
    if (g.swipe && millis() >= cooldownUntil) {
      applySwipe((int8_t)g.dir, g.steps);
      fireOriginX = (int16_t)t.curX;
      fireOriginY = (int16_t)t.curY;
    }
    return;
  }

  if (!t.justEnded || swipeConsumed || firedThisTouch) return;

  GestureResult g = gestureEvaluateOnRelease(
      (int16_t)t.startX, (int16_t)t.startY,
      (int16_t)t.endX, (int16_t)t.endY);
  if (g.swipe) {
    applySwipe((int8_t)g.dir, g.steps);
    return;
  }

  const UiButton btn = uiHitTest((int16_t)t.endX, (int16_t)t.endY);
  if (btn != UI_BTN_NONE && millis() >= cooldownUntil) {
    lastTapMs = 0;
    if (btn == UI_BTN_SETTINGS) {
      DBG_PRINTLN("[UI] entered Settings screen");
      lastActivityMs = millis();
      uiShowSettings();
    } else if (btn == UI_BTN_VOL_DOWN) applySwipe(-1, 1);
    else if (btn == UI_BTN_VOL_UP) applySwipe(1, 1);
    else if (btn == UI_BTN_PLAY && volumePlayPause()) uiOnPlayPause();
    else if (btn == UI_BTN_MUTE && volumeToggleMute()) uiOnMuteChanged();
    cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
    return;
  }

  const uint32_t held = millis() - t.startMs;
  const int16_t move = max(abs((int)t.endX - (int)t.startX),
                           abs((int)t.endY - (int)t.startY));
  if (held > TAP_MAX_MS || move > TAP_SLOP_PX) return;

  const bool isDouble = (millis() - lastTapMs) <= DOUBLE_TAP_MS &&
                        abs((int)t.endX - lastTapX) <= TAP_SLOP_PX &&
                        abs((int)t.endY - lastTapY) <= TAP_SLOP_PX;
  lastTapMs = millis();
  lastTapX = (int16_t)t.endX;
  lastTapY = (int16_t)t.endY;
  if (!isDouble || millis() < cooldownUntil) return;

  lastTapMs = 0;
  if (volumePlayPause()) uiOnPlayPause();
  cooldownUntil = millis() + GESTURE_COOLDOWN_MS;
}

void loop() {
  handleUserButton();
  bleHidTick();
  timeSyncTick();
  if (timeSyncConsumeHostUpdate() && uiIsClock()) uiClockRefresh();
  uiTick();
  ledShow(volumeActiveConn());

  if (millis() - lastTouchPoll >= TOUCH_POLL_MS) {
    lastTouchPoll = millis();
    touchPoll();
    handleTouchGestures();
  }

  if (millis() - lastConnPoll >= CONN_POLL_MS) {
    lastConnPoll = millis();
    volumePollConnections();
  }

  if (!uiIsClock() && !uiIsSettings() && !touchState().touching &&
      (millis() - lastActivityMs) >= CLOCK_IDLE_MS) {
    uiShowClock();
  }
}
