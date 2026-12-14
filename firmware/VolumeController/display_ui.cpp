// High-contrast AMOLED UI with large thumb buttons.
// After the first paint, only the number, bar, connection, and
// mute-button state update — no full-screen flash.

#include <string.h>
#include <math.h>
#include <Arduino_GFX_Library.h>
#include "display_ui.h"
#include "hid_interface.h"
#include "time_sync.h"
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
static uint8_t  lastClockSec = 255;
static uint8_t  lastClockMin = 255;
static uint8_t  lastClockDay = 255;
static uint8_t galleryIndex = 0;

static const uint16_t PINK_BG = 0xFDF7;
static const uint16_t ROSE = 0xE9B6;
static const uint16_t LAVENDER = 0xCDBF;
static const uint16_t PLUM = 0x7018;
static const uint16_t HOT_PINK = 0xF1B3;

static const int16_t CLK_DAY_Y  = 98;
static const int16_t CLK_HM_Y   = 156;
static const int16_t CLK_HM_H   = 80;
static const int16_t CLK_LINE_Y = 242;
static const int16_t CLK_SEC_Y  = 260;
static const int16_t CLK_SEC_H  = 36;
static const int16_t CLK_DATE_Y = 320;
static const int16_t CLK_HINT_Y = 414;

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
  if (clockMode && inRect(px, py, SET_X, 45, SET_W, 28)) return UI_BTN_SETTINGS;
  if (inRect(px, py, SET_X, SET_Y, SET_W, SET_H)) {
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

static void drawSmiley(int cx, int cy, uint8_t face) {
  gfx->fillCircle(cx, cy, 66, 0xFFE0);
  gfx->drawCircle(cx, cy, 66, PLUM);
  gfx->fillCircle(cx - 23, cy - 14, 6, PLUM);
  gfx->fillCircle(cx + 23, cy - 14, 6, PLUM);
  if (face == 1) {
    gfx->drawFastHLine(cx - 31, cy - 14, 16, PLUM);
    gfx->drawFastHLine(cx + 15, cy - 14, 16, PLUM);
    gfx->fillCircle(cx, cy + 20, 12, HOT_PINK);
  } else if (face == 2) {
    gfx->fillCircle(cx, cy + 18, 12, PLUM);
  } else if (face == 3) {
    gfx->drawCircle(cx, cy + 20, 10, PLUM);
  } else {
    gfx->drawFastHLine(cx - 22, cy + 22, 44, PLUM);
    gfx->fillCircle(cx - 44, cy + 16, 8, HOT_PINK);
    gfx->fillCircle(cx + 44, cy + 16, 8, HOT_PINK);
  }
}

static void drawGallery() {
  gfx->fillScreen(PINK_BG);
  gfx->fillCircle(16, 52, 38, ROSE);
  gfx->fillCircle(353, 172, 44, LAVENDER);
  gfx->fillRoundRect(22, 10, 324, 28, 14, 0xFFFF);
  centerText("PINK DAYDREAM", 16, 2, PLUM);
  gfx->fillRoundRect(SET_X, 45, SET_W, 28, 12, 0xFFFF);
  gfx->drawRoundRect(SET_X, 45, SET_W, 28, 12, PLUM);
  textInBox("SET", SET_X, 45, SET_W, 28, 1, PLUM);

  if (galleryIndex % 4 == 0) {
    drawSmiley(184, 139, (galleryIndex / 4) % 4);
    centerText("SMILE BRIGHT", 218, 2, PLUM);
  } else if (galleryIndex % 4 == 1) {
    // Compact sports car illustration.
    gfx->fillRoundRect(54, 146, 260, 53, 20, HOT_PINK);
    gfx->fillTriangle(102, 148, 142, 98, 230, 98, ROSE);
    gfx->fillTriangle(142, 98, 230, 98, 268, 148, ROSE);
    gfx->fillRect(143, 109, 77, 31, LAVENDER);
    gfx->fillCircle(108, 198, 21, PLUM); gfx->fillCircle(270, 198, 21, PLUM);
    gfx->fillCircle(108, 198, 9, 0xFFFF); gfx->fillCircle(270, 198, 9, 0xFFFF);
    centerText("ROSE RUNNER", 218, 2, PLUM);
  } else if (galleryIndex % 4 == 2) {
    // Pastel skyline with lit windows.
    gfx->fillRect(62, 106, 62, 96, LAVENDER);
    gfx->fillRect(130, 74, 78, 128, ROSE);
    gfx->fillRect(214, 118, 90, 84, 0xDDBF);
    for (int x=76; x<112; x+=18) for (int y=121; y<185; y+=24) gfx->fillRect(x,y,8,10,0xFFFF);
    for (int x=145; x<194; x+=20) for (int y=90; y<185; y+=25) gfx->fillRect(x,y,9,11,0xFFFF);
    centerText("LAVENDER CITY", 218, 2, PLUM);
  } else {
    // Simple flower: petals, center, stem and leaves.
    gfx->drawLine(184, 154, 184, 206, 0x2645);
    gfx->fillTriangle(184, 190, 150, 176, 168, 169, 0x4D69);
    gfx->fillTriangle(184, 196, 216, 187, 201, 177, 0x4D69);
    for (int a=0; a<6; ++a) {
      float ang = a * 1.0472f;
      gfx->fillCircle(184 + (int)(24*cosf(ang)), 125 + (int)(24*sinf(ang)), 17, a%2 ? ROSE : HOT_PINK);
    }
    gfx->fillCircle(184, 125, 13, 0xFFE0);
    centerText("PETAL PARADE", 218, 2, PLUM);
  }
  for (int i=0; i<4; ++i) gfx->fillCircle(164 + i*14, 254, 4, (i == galleryIndex%4) ? PLUM : ROSE);
  centerText(volumeConnLabel(volumeActiveConn()), 275, 1,
             volumeActiveConn() == CONN_USB ? C_USB : (volumeActiveConn() == CONN_BLE ? C_BLE : C_NONE));
  centerText("SWIPE FOR VOLUME  ·  TAP ART", 292, 1, PLUM);
  gfx->drawFastHLine(28, 306, LCD_WIDTH-56, ROSE);
  paintButtons();
  painted = true;
}

void uiNextGalleryItem() {
  galleryIndex = (galleryIndex + 1) % 16;
  if (clockMode && !settingsMode) drawGallery();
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
  lastClockSec = 255;
  lastClockMin = 255;
  lastClockDay = 255;
}

void uiOnVolumeChanged(int8_t steps) {
  if (settingsMode) return;
  if (clockMode) { drawGallery(); return; }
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
  if (clockMode) { drawGallery(); return; }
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
  if (clockMode) { drawGallery(); return; }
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
  if (clockMode) { drawGallery(); return; }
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
    uiClockTick();
    return;
  }
  if (feedbackUntil && millis() >= feedbackUntil) {
    feedbackUntil = 0;
    feedbackSteps = 0;
    feedbackText[0] = 0;
    clearBand(FB_Y, FB_H);
  }
}

static const char *weekDay(int wday) {
  static const char *days[] = {
    "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY",
    "THURSDAY", "FRIDAY", "SATURDAY"
  };
  if (wday < 0 || wday > 6) wday = 0;
  return days[wday];
}

static const char *monthName(int mon) {
  static const char *months[] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
  };
  if (mon < 0 || mon > 11) mon = 0;
  return months[mon];
}

static void paintDigitalClock(bool full) {
  struct tm t;
  timeSyncNow(&t);

  if (full || (uint8_t)t.tm_mday != lastClockDay) {
    gfx->fillRect(20, CLK_DAY_Y, LCD_WIDTH - 40, 28, C_BG);
    centerText(weekDay(t.tm_wday), CLK_DAY_Y, 2, C_DIM);

    gfx->fillRect(20, CLK_DATE_Y, LCD_WIDTH - 40, 28, C_BG);
    char dateBuf[24];
    snprintf(dateBuf, sizeof(dateBuf), "%d %s %d",
             t.tm_mday, monthName(t.tm_mon), t.tm_year + 1900);
    centerText(dateBuf, CLK_DATE_Y, 2, C_DIM);
    lastClockDay = (uint8_t)t.tm_mday;
  }

  if (full || (uint8_t)t.tm_min != lastClockMin) {
    gfx->fillRect(8, CLK_HM_Y, LCD_WIDTH - 16, CLK_HM_H, C_BG);
    char hm[8];
    snprintf(hm, sizeof(hm), "%02d:%02d", t.tm_hour, t.tm_min);
    centerText(hm, CLK_HM_Y, 8, C_TEXT);
    lastClockMin = (uint8_t)t.tm_min;
  }

  gfx->fillRect(120, CLK_SEC_Y, LCD_WIDTH - 240, CLK_SEC_H, C_BG);
  char sec[8];
  snprintf(sec, sizeof(sec), "%02d", t.tm_sec);
  centerText(sec, CLK_SEC_Y, 3, C_SEC);
}

bool uiIsClock() {
  return clockMode;
}

void uiShowClock() {
  settingsMode = false;
  lastSettingsSig = 0xFFFFFFFF;
  clockMode = true;
  lastClockSec = 255;
  lastClockMin = 255;
  lastClockDay = 255;
  painted = false;

  drawGallery();
}

void uiShowVolume() {
  clockMode = false;
  lastClockSec = 255;
  lastClockMin = 255;
  lastClockDay = 255;
  uiDrawFull();
}

void uiClockTick() {
  (void)lastClockSec;
}

void uiClockRefresh() {
  if (!clockMode) return;
  drawGallery();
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
