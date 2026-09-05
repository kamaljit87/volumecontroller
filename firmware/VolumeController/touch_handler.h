#pragma once

#include <Arduino.h>

struct TouchSample {
  bool active;
  uint16_t x;
  uint16_t y;
};

struct TouchGestureState {
  bool touching;
  bool justStarted;
  bool justEnded;
  bool longPressFired;
  uint16_t startX;
  uint16_t startY;
  uint16_t curX;
  uint16_t curY;
  uint16_t endX;
  uint16_t endY;
  uint32_t startMs;
};

void touchInit();
void touchPoll();
const TouchGestureState &touchState();
bool touchReadRaw(uint16_t &x, uint16_t &y);
