// Thumb-friendly swipe detection.
// The whole 368×448 panel is the swipe surface. A large thumb rarely
// travels in a straight line, so a diagonal still counts when |dx|
// dominates |dy| (THUMB_HORIZONTAL_RATIO). Taps and mostly-vertical
// strokes are ignored.

#include <string.h>
#include "gesture_handler.h"
#include "config.h"
#include "debug.h"

void gestureReset() {}

uint8_t gestureStepsFromDistance(uint16_t absDx) {
  if (absDx >= LONG_SWIPE_DISTANCE) return LONG_SWIPE_STEPS;
  if (absDx >= MEDIUM_SWIPE_DISTANCE) return MEDIUM_SWIPE_STEPS;
  return SHORT_SWIPE_STEPS;
}

bool gestureIsLongPress(uint32_t heldMs, int16_t moveX, int16_t moveY) {
  if (heldMs < LONG_PRESS_MS) return false;
  return (abs(moveX) <= LONG_PRESS_SLOP_PX) &&
         (abs(moveY) <= LONG_PRESS_SLOP_PX);
}

GestureResult gestureEvaluateOnRelease(int16_t startX, int16_t startY,
                                       int16_t endX, int16_t endY) {
  GestureResult r;
  memset(&r, 0, sizeof(r));

  r.deltaX = endX - startX;
  r.deltaY = endY - startY;
  uint16_t absDx = (uint16_t)abs(r.deltaX);
  uint16_t absDy = (uint16_t)abs(r.deltaY);
  r.distance = absDx;

  if (absDx < MIN_SWIPE_DISTANCE) return r;

  // Horizontal must dominate, with slack for a fat thumb.
  if ((float)absDx < (float)absDy * THUMB_HORIZONTAL_RATIO) return r;

  r.swipe = true;
  r.dir = (r.deltaX > 0) ? SWIPE_RIGHT : SWIPE_LEFT;
  r.steps = gestureStepsFromDistance(absDx);
  if (r.steps > MAX_VOLUME_STEPS) r.steps = MAX_VOLUME_STEPS;

  DBG_PRINT("[GESTURE] %s  distance=%u  steps=%u\n",
            r.dir == SWIPE_RIGHT ? "RIGHT / VOL+" : "LEFT / VOL-",
            r.distance, r.steps);
  return r;
}
