# Local libraries

`scripts/setup.sh` downloads:

- **Arduino_GFX** — Makerfabs 1.3.7 fork with `Arduino_SH8601` and `Display_Brightness()`. Stock Library Manager GFX 1.3.7 does **not** include this driver.
- **ESP32_BLE_Keyboard** — T-vK library, patched for NimBLE + Just Works pairing.

NimBLE-Arduino 1.4.3 and Adafruit NeoPixel still come from the Arduino Library Manager or PlatformIO `lib_deps`.
