#pragma once

#include <Arduino.h>

enum SwipeDir : int8_t {
  SWIPE_NONE = 0,
  SWIPE_RIGHT = 1,
  SWIPE_LEFT = -1,
};

struct GestureResult {
  bool swipe;
  bool muteToggle;
  SwipeDir dir;
  int16_t deltaX;
  int16_t deltaY;
  uint16_t distance;
  uint8_t steps;
};

void gestureReset();
GestureResult gestureEvaluateOnRelease(int16_t startX, int16_t startY,
                                       int16_t endX, int16_t endY);
bool gestureIsLongPress(uint32_t heldMs, int16_t moveX, int16_t moveY);
uint8_t gestureStepsFromDistance(uint16_t absDx);
