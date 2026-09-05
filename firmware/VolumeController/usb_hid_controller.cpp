// USB HID Consumer Control via ESP32-S3 TinyUSB.

#include <Arduino.h>
#include "config.h"
#include "debug.h"
#include "hid_interface.h"

#include <USB.h>
#include <USBHIDConsumerControl.h>

static USBHIDConsumerControl cc;
static bool started = false;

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

static void pulse(uint16_t usage) {
  cc.press(usage);
  delay(USB_HID_HOLD_MS);
  cc.release();
  delay(USB_HID_GAP_MS);
}

extern "C" void usbHidVolumeSteps(int dir, int steps) {
  if (!started || !tud_mounted() || steps <= 0) return;
  const uint16_t usage = (dir > 0)
      ? CONSUMER_CONTROL_VOLUME_INCREMENT
      : CONSUMER_CONTROL_VOLUME_DECREMENT;
  for (int i = 0; i < steps; i++) pulse(usage);
}

extern "C" void usbHidMute(void) {
  if (!started || !tud_mounted()) return;
  pulse(CONSUMER_CONTROL_MUTE);
}

extern "C" void usbHidPlayPause(void) {
  if (!started || !tud_mounted()) return;
  pulse(CONSUMER_CONTROL_PLAY_PAUSE);
}
