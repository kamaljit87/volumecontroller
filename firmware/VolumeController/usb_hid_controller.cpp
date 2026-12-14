// USB HID Consumer Control via ESP32-S3 TinyUSB.

#include <Arduino.h>
#include "config.h"
#include "debug.h"
#include "hid_interface.h"

#include <USB.h>
#include <USBHIDConsumerControl.h>

static USBHIDConsumerControl cc;
static bool started = false;
static uint16_t reportQueue[16];
static uint8_t qHead = 0, qTail = 0;
static bool reportActive = false, reportPressed = false;
static uint16_t activeUsage = 0;
static uint32_t reportDue = 0;

static void enqueue(uint16_t usage, int count = 1) {
  while (count-- > 0) {
    const uint8_t next = (uint8_t)((qHead + 1) % 16);
    if (next == qTail) break;
    reportQueue[qHead] = usage;
    qHead = next;
  }
}

extern "C" bool tud_mounted(void);

extern "C" void usbHidBegin(void) {
  if (started) return;
  DBG_PRINTLN("[USB] ConsumerControl.begin()");
  USB.manufacturerName("MaTouch");
  USB.productName("MaTouch Volume");
  USB.serialNumber("MTEA18FT-VC");
  cc.begin();
  USB.begin();
  started = true;
}

extern "C" int usbHidReady(void) {
  if (!started) return 0;
  return tud_mounted() ? 1 : 0;
}

extern "C" void usbHidTick(void) {
  if (!started || !tud_mounted()) { reportActive = false; qTail = qHead; return; }
  const uint32_t now = millis();
  if (reportActive) {
    if (now < reportDue) return;
    if (reportPressed) {
      cc.release();
      reportPressed = false;
      reportDue = now + USB_HID_GAP_MS;
      return;
    }
    reportActive = false;
  }
  if (qTail == qHead) return;
  activeUsage = reportQueue[qTail];
  qTail = (uint8_t)((qTail + 1) % 16);
  cc.press(activeUsage);
  reportPressed = true;
  reportActive = true;
  reportDue = now + USB_HID_HOLD_MS;
}

extern "C" void usbHidVolumeSteps(int dir, int steps) {
  if (!started || !tud_mounted() || steps <= 0) return;
  const uint16_t usage = (dir > 0)
      ? CONSUMER_CONTROL_VOLUME_INCREMENT
      : CONSUMER_CONTROL_VOLUME_DECREMENT;
  enqueue(usage, steps);
}

extern "C" void usbHidMute(void) {
  if (!started || !tud_mounted()) return;
  enqueue(CONSUMER_CONTROL_MUTE);
}

extern "C" void usbHidPlayPause(void) {
  if (!started || !tud_mounted()) return;
  enqueue(CONSUMER_CONTROL_PLAY_PAUSE);
}
