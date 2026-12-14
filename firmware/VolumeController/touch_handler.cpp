// FT3168 capacitive touch — same I2C register map as Makerfabs'
// Arduino_FT3x68 wrapper (FT6336-compatible):
//   0x02  number of touches
//   0x03  P1_XH / P1_XL / P1_YH / P1_YL
// Coordinate space matches the 368×448 panel at rotation 0.

#include <string.h>
#include <Wire.h>
#include "touch_handler.h"
#include "gesture_handler.h"
#include "config.h"
#include "debug.h"

#define FT_REG_NUM_TOUCHES  0x02
#define FT_REG_P1_XH        0x03

static TouchGestureState gTouch;
static uint8_t seenDown = 0;
static uint8_t seenUp = 0;
static bool longArmed = false;
static uint8_t ftDead = 0;
static uint32_t ftQuietUntil = 0;
static uint8_t resetPhase = 0;
static uint32_t resetAt = 0;

static uint8_t ftReadReg(uint8_t reg) {
  Wire.beginTransmission((uint8_t)FT3168_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0xFF;
  if (Wire.requestFrom((uint8_t)FT3168_ADDR, (uint8_t)1) != 1) return 0xFF;
  return Wire.available() ? Wire.read() : 0;
}

bool touchReadRaw(uint16_t &x, uint16_t &y) {
  uint8_t n = ftReadReg(FT_REG_NUM_TOUCHES);
  if (n == 0 || n > 5) return false;

  Wire.beginTransmission((uint8_t)FT3168_ADDR);
  Wire.write(FT_REG_P1_XH);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)FT3168_ADDR, (uint8_t)4) != 4) return false;
  if (Wire.available() < 4) return false;

  uint8_t xh = Wire.read();
  uint8_t xl = Wire.read();
  uint8_t yh = Wire.read();
  uint8_t yl = Wire.read();

  x = ((xh & 0x0F) << 8) | xl;
  y = ((yh & 0x0F) << 8) | yl;
  if (x >= LCD_WIDTH || y >= LCD_HEIGHT) return false;
  return true;
}

static void ftResetPulse() {
  DBG_PRINTLN("[TOUCH] FT3168 not ACKing — reset pulse");
  digitalWrite(TP_RST, LOW);
  resetPhase = 1;
  resetAt = millis() + 10;
  ftDead = 0;
}

void touchInit() {
  memset(&gTouch, 0, sizeof(gTouch));

  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);
  delay(10);
  digitalWrite(TP_RST, HIGH);
  delay(100);

  Wire.begin(IIC_SDA, IIC_SCL, TOUCH_I2C_HZ);
  Wire.setTimeOut(25);
  pinMode(TP_INT, INPUT_PULLUP);
  delay(50);

  Wire.beginTransmission((uint8_t)FT3168_ADDR);
  if (Wire.endTransmission() == 0) {
    DBG_PRINTLN("[TOUCH] FT3168 found at 0x38");
  } else {
    DBG_PRINTLN("[TOUCH] FT3168 NOT found at 0x38");
  }
}

const TouchGestureState &touchState() {
  return gTouch;
}

void touchPoll() {
  gTouch.justStarted = false;
  gTouch.justEnded = false;
  gTouch.longPressFired = false;

  if (resetPhase != 0) {
    if (millis() < resetAt) return;
    if (resetPhase == 1) {
      digitalWrite(TP_RST, HIGH);
      resetPhase = 2;
      resetAt = millis() + 120;
    } else {
      resetPhase = 0;
      ftQuietUntil = millis() + FT3168_RESET_SETTLE_MS;
    }
    return;
  }

  Wire.beginTransmission((uint8_t)FT3168_ADDR);
  if (Wire.endTransmission() != 0) {
    if (++ftDead >= 25) ftResetPulse();
    return;
  }
  ftDead = 0;
  if (millis() < ftQuietUntil) return;

  uint16_t x = 0, y = 0;
  bool raw = touchReadRaw(x, y);
  if (raw) {
    seenUp = 0;
    if (seenDown < TOUCH_DEBOUNCE_COUNT) seenDown++;
  } else {
    seenDown = 0;
    if (seenUp < TOUCH_DEBOUNCE_COUNT) seenUp++;
  }

  bool active = gTouch.touching
                    ? (seenUp < TOUCH_DEBOUNCE_COUNT)
                    : (seenDown >= TOUCH_DEBOUNCE_COUNT);

  if (active && gTouch.touching && !raw) return;

  if (active && !gTouch.touching) {
    gTouch.touching = true;
    gTouch.justStarted = true;
    longArmed = true;
    gTouch.startX = gTouch.curX = x;
    gTouch.startY = gTouch.curY = y;
    gTouch.startMs = millis();
    DBG_PRINT("[TOUCH] start  x=%u  y=%u\n", x, y);
  } else if (active && gTouch.touching) {
    gTouch.curX = x;
    gTouch.curY = y;
    int16_t mx = (int16_t)gTouch.curX - (int16_t)gTouch.startX;
    int16_t my = (int16_t)gTouch.curY - (int16_t)gTouch.startY;
    if (longArmed &&
        gestureIsLongPress(millis() - gTouch.startMs, mx, my)) {
      longArmed = false;
      gTouch.longPressFired = true;
      DBG_PRINT("[TOUCH] long-press at %u,%u\n", gTouch.startX, gTouch.startY);
    }
  } else if (!active && gTouch.touching) {
    gTouch.touching = false;
    gTouch.justEnded = true;
    gTouch.endX = gTouch.curX;
    gTouch.endY = gTouch.curY;
    seenDown = 0;
    seenUp = 0;
    DBG_PRINT("[TOUCH] end    x=%u  y=%u\n", gTouch.endX, gTouch.endY);
  }
}
