#pragma once

#include <Arduino.h>
#include "volume_controller.h"

enum UiButton : uint8_t {
  UI_BTN_NONE = 0,
  UI_BTN_VOL_DOWN,
  UI_BTN_VOL_UP,
  UI_BTN_PLAY,
  UI_BTN_MUTE,
  UI_BTN_SETTINGS,
  UI_BTN_SET_ACTION,
  UI_BTN_SET_POWER,
  UI_BTN_SET_BACK,
};

void uiInit();
void uiDrawFull();
void uiOnVolumeChanged(int8_t feedbackSteps);
void uiOnMuteChanged();
void uiOnPlayPause();
void uiOnConnChanged(ConnMode mode);
void uiTick();
UiButton uiHitTest(int16_t x, int16_t y);
bool uiIsClock();
void uiShowClock();
void uiShowVolume();
void uiClockTick();
void uiClockRefresh();
bool uiIsSettings();
void uiShowSettings();
void uiNextGalleryItem();
