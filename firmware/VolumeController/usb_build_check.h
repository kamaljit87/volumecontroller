// Fail the build if USB-OTG / TinyUSB is not selected.
// This board's Type-C is native ESP32-S3 USB. Hardware CDC+JTAG
// compiles, but HID media keys will not enumerate.
//
// Use scripts/flash.sh, or in Arduino IDE:
//   USB Mode        = USB-OTG (TinyUSB)
//   USB CDC On Boot = Enabled

#pragma once

#if !defined(ARDUINO_USB_MODE) || (ARDUINO_USB_MODE != 0)
#error USB Mode must be USB-OTG (TinyUSB). Run scripts/flash.sh, or set Tools → USB Mode → USB-OTG (TinyUSB).
#endif

#if !defined(ARDUINO_USB_CDC_ON_BOOT) || (ARDUINO_USB_CDC_ON_BOOT != 1)
#error USB CDC On Boot must be Enabled so HID and Serial can share the Type-C port.
#endif
