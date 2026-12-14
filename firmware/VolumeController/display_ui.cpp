// High-contrast AMOLED UI with large thumb buttons.
// After the first paint, only the number, bar, connection, and
// mute-button state update — no full-screen flash.

#include <string.h>
#include <math.h>
#include <Arduino_GFX_Library.h>
#include "display_ui.h"
#include "hid_interface.h"
#include "config.h"
#include "debug.h"

extern Arduino_GFX *gfx;

static const uint16_t C_BG      = 0x0000;
static const uint16_t C_TEXT    = 0xFFFF;
static const uint16_t C_DIM     = 0x7BEF;
static const uint16_t C_BAR     = 0x07FF;
static const uint16_t C_BAR_BG  = 0x2104;
static const uint16_t C_USB     = 0x07E0;
static const uint16_t C_BLE     = 0x5D1F;
static const uint16_t C_NONE    = 0xFBE0;
static const uint16_t C_MUTE    = 0xF800;
static const uint16_t C_PLUS    = 0x07E0;
static const uint16_t C_MINUS   = 0xFD20;
static const uint16_t C_BTN     = 0x1C2E;
static const uint16_t C_BTN_EDGE= 0x5AEB;
static const uint16_t C_PLAY    = 0x07E0;
static const uint16_t C_SEC     = 0x07FF;
static const uint16_t C_LINE    = 0x0C4A;

static const int16_t CONN_Y = 20;
static const int16_t CONN_H = 22;
static const int16_t PCT_Y  = 50;
static const int16_t PCT_H  = 56;
static const int16_t BAR_X  = 28;
static const int16_t BAR_Y  = 118;
static const int16_t BAR_W  = LCD_WIDTH - 56;
static const int16_t BAR_H  = 36;
static const int16_t FB_Y   = 166;
static const int16_t FB_H   = 30;

static const int16_t BTN_GAP = 12;
static const int16_t BTN_X0  = 18;
static const int16_t BTN_Y0  = 210;
static const int16_t BTN_W   = 160;
static const int16_t BTN_H   = 100;

static uint32_t feedbackUntil = 0;
static int8_t   feedbackSteps = 0;
static char     feedbackText[12] = "";
static uint16_t feedbackColor = 0xFFFF;
static bool     painted = false;
static bool     clockMode = false;
static bool     settingsMode = false;
static uint32_t lastSettingsSig = 0xFFFFFFFF;
static uint8_t slideshowIndex = 0;
static uint8_t transitionStep = 0;
static uint32_t lastSlideMs = 0;
static uint32_t lastTransitionMs = 0;

static const uint16_t SLIDE_PINK = 0xFCF4;
static const uint16_t SLIDE_ROSE = 0xF2B7;
static const uint16_t SLIDE_LAVENDER = 0xD5BF;
static const uint16_t SLIDE_PLUM = 0x7018;
static const uint16_t SLIDE_GREEN = 0x4D69;
static const uint16_t SLIDE_SKY = 0xC71F;

static const int16_t SET_X = 250;
static const int16_t SET_Y = 12;
static const int16_t SET_W = 100;
static const int16_t SET_H = 38;

static const int16_t S_BTN_X = 18;
static const int16_t S_BTN_W = LCD_WIDTH - 36;
static const int16_t S_BTN_H = 76;
static const int16_t S_ACT_Y = 168;
static const int16_t S_PWR_Y = 256;
static const int16_t S_BACK_Y = 344;

static void btnRect(UiButton id, int16_t &x, int16_t &y, int16_t &w, int16_t &h) {
  w = BTN_W;
  h = BTN_H;
  switch (id) {
    case UI_BTN_VOL_DOWN: x = BTN_X0; y = BTN_Y0; break;
    case UI_BTN_VOL_UP:   x = BTN_X0 + BTN_W + BTN_GAP; y = BTN_Y0; break;
    case UI_BTN_PLAY:     x = BTN_X0; y = BTN_Y0 + BTN_H + BTN_GAP; break;
    case UI_BTN_MUTE:     x = BTN_X0 + BTN_W + BTN_GAP; y = BTN_Y0 + BTN_H + BTN_GAP; break;
    default: x = y = w = h = 0; break;
  }
}

static bool inRect(int16_t px, int16_t py, int16_t x, int16_t y, int16_t w, int16_t h) {
  return px >= x && px < x + w && py >= y && py < y + h;
}

UiButton uiHitTest(int16_t px, int16_t py) {
  if (settingsMode) {
    if (inRect(px, py, S_BTN_X, S_PWR_Y, S_BTN_W, S_BTN_H)) return UI_BTN_SET_POWER;
    if (inRect(px, py, S_BTN_X, S_BACK_Y, S_BTN_W, S_BTN_H)) return UI_BTN_SET_BACK;
    const int st = bleHidUiState();
    if ((st == 1 || st == 2 || st == 3) &&
        inRect(px, py, S_BTN_X, S_ACT_Y, S_BTN_W, S_BTN_H)) {
      return UI_BTN_SET_ACTION;
    }
    return UI_BTN_NONE;
  }
  if (!clockMode && inRect(px, py, SET_X, SET_Y, SET_W, SET_H)) {
    return UI_BTN_SETTINGS;
  }
  const UiButton ids[] = {
    UI_BTN_VOL_DOWN, UI_BTN_VOL_UP, UI_BTN_PLAY, UI_BTN_MUTE
  };
  for (uint8_t i = 0; i < 4; i++) {
    int16_t x, y, w, h;
    btnRect(ids[i], x, y, w, h);
    if (inRect(px, py, x, y, w, h)) return ids[i];
  }
  return UI_BTN_NONE;
}

static void centerText(const char *text, int16_t y, uint8_t size, uint16_t color) {
  int16_t x1, y1;
  uint16_t w, h;
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->getTextBounds(text, 0, 0, &x1, &y1, &w, &h);
  gfx->setCursor((LCD_WIDTH - (int16_t)w) / 2, y);
  gfx->print(text);
}

static void textInBox(const char *text, int16_t x, int16_t y, int16_t w, int16_t h,
                      uint8_t size, uint16_t color) {
  int16_t x1, y1;
  uint16_t tw, th;
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);
  gfx->setCursor(x + (w - (int16_t)tw) / 2, y + (h - (int16_t)th) / 2);
  gfx->print(text);
}

static void clearBand(int16_t y, int16_t h) {
  gfx->fillRect(SAFE_INSET + 4, y, LCD_WIDTH - 2 * SAFE_INSET - 8, h, C_BG);
}

static void drawBar(uint8_t percent, bool muted) {
  gfx->fillRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, 12, C_BAR_BG);
  int16_t fill = (int16_t)((int32_t)(BAR_W - 6) * (muted ? 0 : percent) / 100);
  if (fill > 0) {
    gfx->fillRoundRect(BAR_X + 3, BAR_Y + 3, fill, BAR_H - 6, 9,
                       muted ? C_MUTE : C_BAR);
  }
  gfx->drawRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, 12, C_DIM);
}

static uint16_t connColor(ConnMode mode) {
  if (mode == CONN_USB) return C_USB;
  if (mode == CONN_BLE) return C_BLE;
  return C_NONE;
}

static void drawOneButton(UiButton id) {
  int16_t x, y, w, h;
  btnRect(id, x, y, w, h);
  const bool muteOn = (id == UI_BTN_MUTE) && volumeGet().muted;
  const uint16_t fill = muteOn ? 0x4800 : C_BTN;
  const uint16_t edge = muteOn ? C_MUTE : C_BTN_EDGE;
  gfx->fillRoundRect(x, y, w, h, 18, fill);
  gfx->drawRoundRect(x, y, w, h, 18, edge);
  gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 17, edge);

  const int16_t cx = x + w / 2;
  const int16_t cy = y + h / 2 - 10;

  if (id == UI_BTN_VOL_DOWN) {
    gfx->fillRoundRect(cx - 28, cy - 5, 56, 10, 4, C_MINUS);
    textInBox("VOL -", x, y + 58, w, 28, 2, C_TEXT);
  } else if (id == UI_BTN_VOL_UP) {
    gfx->fillRoundRect(cx - 28, cy - 5, 56, 10, 4, C_PLUS);
    gfx->fillRoundRect(cx - 5, cy - 28, 10, 56, 4, C_PLUS);
    textInBox("VOL +", x, y + 58, w, 28, 2, C_TEXT);
  } else if (id == UI_BTN_PLAY) {
    gfx->fillTriangle(cx - 18, cy - 20, cx - 18, cy + 20, cx + 22, cy, C_PLAY);
    textInBox("PLAY", x, y + 58, w, 28, 2, C_TEXT);
  } else if (id == UI_BTN_MUTE) {
    textInBox(muteOn ? "MUTED" : "MUTE", x, y + 28, w, 40, 3,
              muteOn ? C_MUTE : C_TEXT);
  }
}

static void paintButtons() {
  drawOneButton(UI_BTN_VOL_DOWN);
  drawOneButton(UI_BTN_VOL_UP);
  drawOneButton(UI_BTN_PLAY);
  drawOneButton(UI_BTN_MUTE);
}

static void paintPercentAndBar() {
  VolumeState v = volumeGet();
  clearBand(PCT_Y, PCT_H);
  if (v.muted) {
    centerText("MUTED", PCT_Y + 6, 3, C_MUTE);
  } else {
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", v.percent);
    centerText(pct, PCT_Y, 6, C_TEXT);
  }

  clearBand(FB_Y, FB_H);
  if (feedbackUntil && millis() < feedbackUntil) {
    if (feedbackText[0]) {
      centerText(feedbackText, FB_Y, 2, feedbackColor);
    } else if (feedbackSteps != 0) {
      char fb[8];
      snprintf(fb, sizeof(fb), "%+d", feedbackSteps);
      centerText(fb, FB_Y, 2, feedbackSteps > 0 ? C_PLUS : C_MINUS);
    }
  }

  drawBar(v.percent, v.muted);
}

static void drawSettingsChip() {
  gfx->fillRoundRect(SET_X, SET_Y, SET_W, SET_H, 12, C_BTN);
  gfx->drawRoundRect(SET_X, SET_Y, SET_W, SET_H, 12, C_BTN_EDGE);
  textInBox("SET", SET_X, SET_Y, SET_W, SET_H, 2, C_TEXT);
}

static void paintConn() {
  gfx->fillRect(SAFE_INSET + 4, CONN_Y, SET_X - SAFE_INSET - 12, CONN_H, C_BG);
  ConnMode mode = volumeActiveConn();
  gfx->setTextSize(1);
  gfx->setTextColor(connColor(mode));
  gfx->setCursor(24, CONN_Y);
  gfx->print(volumeConnLabel(mode));
  drawSettingsChip();
}

void uiDrawFull() {
  clockMode = false;
  settingsMode = false;
  lastSettingsSig = 0xFFFFFFFF;
  gfx->fillScreen(C_BG);
  gfx->drawRoundRect(SAFE_INSET, SAFE_INSET,
                     LCD_WIDTH - 2 * SAFE_INSET,
                     LCD_HEIGHT - 2 * SAFE_INSET,
                     CORNER_RADIUS, 0x2104);
  paintConn();
  paintPercentAndBar();
  paintButtons();
  painted = true;
}

void uiInit() {
  feedbackUntil = 0;
  feedbackSteps = 0;
  feedbackText[0] = 0;
  painted = false;
  clockMode = false;
  settingsMode = false;
  lastSettingsSig = 0xFFFFFFFF;
  slideshowIndex = 0;
  transitionStep = 0;
  lastSlideMs = 0;
}

void uiOnVolumeChanged(int8_t steps) {
  if (settingsMode) return;
  if (clockMode) uiShowVolume();
  feedbackSteps = steps;
  feedbackText[0] = 0;
  feedbackUntil = millis() + UI_FEEDBACK_MS;
  if (!painted) {
    uiDrawFull();
    return;
  }
  paintPercentAndBar();
}

void uiOnPlayPause() {
  if (settingsMode) return;
  if (clockMode) uiShowVolume();
  feedbackSteps = 0;
  strncpy(feedbackText, "PLAY", sizeof(feedbackText) - 1);
  feedbackText[sizeof(feedbackText) - 1] = 0;
  feedbackColor = C_PLAY;
  feedbackUntil = millis() + UI_FEEDBACK_MS;
  if (!painted) {
    uiDrawFull();
    return;
  }
  paintPercentAndBar();
}

void uiOnMuteChanged() {
  if (settingsMode) return;
  if (clockMode) uiShowVolume();
  feedbackSteps = 0;
  feedbackText[0] = 0;
  feedbackUntil = 0;
  if (!painted) {
    uiDrawFull();
    return;
  }
  paintPercentAndBar();
  drawOneButton(UI_BTN_MUTE);
}

void uiOnConnChanged(ConnMode mode) {
  (void)mode;
  if (settingsMode) {
    lastSettingsSig = 0xFFFFFFFF;
    return;
  }
  if (clockMode) return;
  if (!painted) {
    uiDrawFull();
    return;
  }
  paintConn();
}

static uint32_t settingsSig() {
  uint32_t sig = (uint32_t)bleHidUiState();
  char name[32] = "";
  bleHidPeerName(name, sizeof(name));
  for (uint8_t i = 0; name[i]; i++) sig = sig * 33u + (uint8_t)name[i];
  return sig;
}

void uiTick() {
  if (settingsMode) {
    const uint32_t sig = settingsSig();
    if (sig != lastSettingsSig) uiShowSettings();
    return;
  }
  if (clockMode) {
    uiSlideshowTick();
    return;
  }
  if (feedbackUntil && millis() >= feedbackUntil) {
    feedbackUntil = 0;
    feedbackSteps = 0;
    feedbackText[0] = 0;
    clearBand(FB_Y, FB_H);
  }
}

static void drawSparkle(int x, int y, uint16_t color, int r) {
  gfx->drawFastHLine(x - r, y, r * 2 + 1, color);
  gfx->drawFastVLine(x, y - r, r * 2 + 1, color);
}

static void drawSmileySlide(uint8_t expression) {
  gfx->fillScreen(SLIDE_PINK);
  gfx->fillCircle(30, 54, 56, SLIDE_LAVENDER);
  gfx->fillCircle(335, 384, 72, SLIDE_ROSE);
  drawSparkle(78, 132, 0xFFFF, 18);
  drawSparkle(294, 92, SLIDE_PLUM, 13);
  gfx->fillCircle(184, 222, 154, 0xFFE0);
  gfx->drawCircle(184, 222, 154, SLIDE_PLUM);
  if (expression == 2) {
    gfx->drawFastHLine(118, 190, 32, SLIDE_PLUM);
    gfx->drawFastHLine(218, 190, 32, SLIDE_PLUM);
  } else {
    gfx->fillCircle(134, 190, 15, SLIDE_PLUM);
    gfx->fillCircle(234, 190, 15, SLIDE_PLUM);
  }
  gfx->fillCircle(93, 249, 18, SLIDE_ROSE);
  gfx->fillCircle(275, 249, 18, SLIDE_ROSE);
  if (expression == 3) {
    gfx->fillCircle(184, 269, 24, SLIDE_PLUM);
  } else if (expression == 1) {
    gfx->fillCircle(184, 267, 42, SLIDE_PLUM);
    gfx->fillRoundRect(147, 243, 74, 18, 8, 0xFFFF);
  } else {
    gfx->drawLine(125, 255, 145, 278, SLIDE_PLUM);
    gfx->drawLine(145, 278, 184, 291, SLIDE_PLUM);
    gfx->drawLine(184, 291, 223, 278, SLIDE_PLUM);
    gfx->drawLine(223, 278, 243, 255, SLIDE_PLUM);
  }
  static const char *captions[] = {"HAPPY DAY", "BIG LAUGH", "SLEEPY", "SURPRISE"};
  centerText(captions[expression % 4], 411, 1, SLIDE_PLUM);
}

static void drawCarSlide() {
  gfx->fillScreen(0xF6DF);
  gfx->fillRect(0, 0, LCD_WIDTH, 250, 0xF6DF);
  gfx->fillCircle(288, 105, 48, 0xFFE0);
  gfx->fillRect(0, 278, LCD_WIDTH, 170, 0x39A7);
  for (int y=300; y<448; y+=32) gfx->drawFastHLine(0, y, LCD_WIDTH, 0x5AEB);
  gfx->fillRoundRect(20, 219, 328, 115, 34, SLIDE_ROSE);
  gfx->fillTriangle(76, 231, 130, 157, 247, 157, SLIDE_ROSE);
  gfx->fillTriangle(130, 157, 247, 157, 299, 231, SLIDE_ROSE);
  gfx->fillRoundRect(139, 173, 95, 47, 10, SLIDE_LAVENDER);
  gfx->fillRoundRect(92, 173, 42, 47, 8, 0xB71F);
  gfx->fillCircle(91, 324, 39, SLIDE_PLUM);
  gfx->fillCircle(278, 324, 39, SLIDE_PLUM);
  gfx->fillCircle(91, 324, 17, 0xFFFF);
  gfx->fillCircle(278, 324, 17, 0xFFFF);
  gfx->fillRoundRect(26, 270, 29, 15, 5, 0xFFE0);
  gfx->fillRoundRect(315, 270, 28, 15, 5, 0xF800);
  centerText("ROSE ROADSTER", 415, 1, 0xFFFF);
}

static void drawBuildingSlide() {
  gfx->fillScreen(0xC71F);
  gfx->fillCircle(72, 82, 43, 0xFFE0);
  gfx->fillRoundRect(28, 198, 314, 250, 5, 0xE71F);
  gfx->fillTriangle(15, 204, 184, 92, 353, 204, SLIDE_PLUM);
  gfx->fillRect(159, 118, 50, 82, SLIDE_ROSE);
  gfx->fillRect(62, 228, 75, 76, 0x9D7F);
  gfx->fillRect(231, 228, 75, 76, 0x9D7F);
  gfx->drawRect(62, 228, 75, 76, 0xFFFF);
  gfx->drawRect(231, 228, 75, 76, 0xFFFF);
  gfx->drawFastVLine(99, 228, 76, 0xFFFF);
  gfx->drawFastHLine(62, 266, 75, 0xFFFF);
  gfx->drawFastVLine(268, 228, 76, 0xFFFF);
  gfx->drawFastHLine(231, 266, 75, 0xFFFF);
  gfx->fillRoundRect(156, 330, 57, 118, 8, 0x7018);
  gfx->fillCircle(203, 389, 3, 0xFFE0);
  gfx->fillCircle(48, 384, 48, SLIDE_GREEN);
  gfx->fillCircle(331, 389, 50, SLIDE_GREEN);
  centerText("LAVENDER HOUSE", 22, 2, 0xFFFF);
}

static void drawFlowerSlide() {
  gfx->fillScreen(0xE7B5);
  gfx->fillCircle(0, 448, 130, SLIDE_GREEN);
  gfx->fillCircle(368, 448, 140, 0x5D69);
  gfx->fillTriangle(184, 221, 54, 319, 178, 338, 0x4D69);
  gfx->fillTriangle(184, 251, 317, 347, 194, 355, 0x5D69);
  gfx->drawLine(184, 230, 184, 448, SLIDE_GREEN);
  const int px[8] = {184, 240, 280, 240, 184, 128, 88, 128};
  const int py[8] = {72, 96, 152, 208, 232, 208, 152, 96};
  for (int i=0; i<8; ++i) gfx->fillCircle(px[i], py[i], 49, (i & 1) ? SLIDE_ROSE : 0xF2B7);
  gfx->fillCircle(184, 152, 43, 0xFFE0);
  for (int i=0; i<18; ++i) {
    const int x = 164 + (i * 23) % 42;
    const int y = 132 + (i * 17) % 42;
    gfx->fillCircle(x, y, 2, 0xA4A5);
  }
  centerText("PETAL DREAM", 414, 2, 0xFFFF);
}

static void drawSlideshowImage(uint8_t index) {
  switch (index % 7) {
    case 0: case 1: case 2: case 3: drawSmileySlide(index); break;
    case 4: drawCarSlide(); break;
    case 5: drawBuildingSlide(); break;
    default: drawFlowerSlide(); break;
  }
}

bool uiIsSlideshow() {
  return clockMode;
}

void uiShowSlideshow() {
  settingsMode = false;
  lastSettingsSig = 0xFFFFFFFF;
  clockMode = true;
  painted = false;
  transitionStep = 0;
  slideshowIndex = 0;
  lastSlideMs = millis();
  drawSlideshowImage(slideshowIndex);
}

void uiShowVolume() {
  clockMode = false;
  transitionStep = 0;
  uiDrawFull();
}

void uiSlideshowTick() {
  if (!clockMode) return;
  const uint32_t now = millis();
  if (transitionStep) {
    if (now - lastTransitionMs < 30) return;
    lastTransitionMs = now;
    if (transitionStep == 1) gfx->fillScreen(SLIDE_PINK);
    else if (transitionStep == 2) gfx->fillScreen(SLIDE_LAVENDER);
    else {
      drawSlideshowImage(slideshowIndex);
      transitionStep = 0;
      lastSlideMs = now;
      return;
    }
    transitionStep++;
    return;
  }
  if (now - lastSlideMs >= SLIDESHOW_INTERVAL_MS) {
    slideshowIndex = (slideshowIndex + 1) % 7;
    transitionStep = 1;
    lastTransitionMs = now;
  }
}

static void drawSettingsButton(int16_t y, const char *label, uint16_t fill,
                               uint16_t edge, uint16_t text) {
  gfx->fillRoundRect(S_BTN_X, y, S_BTN_W, S_BTN_H, 18, fill);
  gfx->drawRoundRect(S_BTN_X, y, S_BTN_W, S_BTN_H, 18, edge);
  gfx->drawRoundRect(S_BTN_X + 1, y + 1, S_BTN_W - 2, S_BTN_H - 2, 17, edge);
  textInBox(label, S_BTN_X, y, S_BTN_W, S_BTN_H, 2, text);
}

static const char *bleStateLabel(int st) {
  switch (st) {
    case 4: return "CONNECTING";
    case 3: return "CONNECTED";
    case 2: return "READY TO PAIR";
    case 1: return "DISCONNECTED";
    default: return "BLUETOOTH OFF";
  }
}

bool uiIsSettings() {
  return settingsMode;
}

void uiShowSettings() {
  clockMode = false;
  settingsMode = true;
  painted = false;

  const int st = bleHidUiState();
  lastSettingsSig = settingsSig();

  gfx->fillScreen(C_BG);
  centerText("SETTINGS", 18, 2, C_TEXT);
  centerText("Bluetooth", 50, 2, C_DIM);
  uint16_t stColor = C_NONE;
  if (st == 3) stColor = C_BLE;
  else if (st == 2 || st == 4) stColor = C_BAR;
  centerText(bleStateLabel(st), 86, 2, stColor);

  if (st == 3) {
    char name[32] = "";
    char addr[24] = "";
    if (bleHidPeerName(name, sizeof(name))) {
      centerText(name, 118, 1, C_TEXT);
    } else if (bleHidPeerAddress(addr, sizeof(addr))) {
      centerText(addr, 118, 1, C_DIM);
    }
  } else {
    centerText(BLE_DEVICE_NAME, 118, 1, C_DIM);
  }

  if (st == 3) {
    drawSettingsButton(S_ACT_Y, "Disconnect", 0x4800, C_MUTE, C_TEXT);
  } else if (st == 2) {
    drawSettingsButton(S_ACT_Y, "Stop Pairing", C_BTN, C_BTN_EDGE, C_TEXT);
  } else if (st == 1) {
    drawSettingsButton(S_ACT_Y, "Start Pairing", 0x1192, C_BLE, C_TEXT);
  }

  if (st == 0) {
    drawSettingsButton(S_PWR_Y, "Bluetooth ON", 0x1192, C_BLE, C_TEXT);
  } else {
    drawSettingsButton(S_PWR_Y, "Bluetooth OFF", C_BTN, C_BTN_EDGE, C_TEXT);
  }
  drawSettingsButton(S_BACK_Y, "Back", C_BTN, C_BTN_EDGE, C_TEXT);
}
