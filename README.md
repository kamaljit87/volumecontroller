# MaTouch Volume Controller

Thumb-sized swipe remote for the **MaTouch ESP32-S3 AMOLED 1.8" FT3168 (MTEA18FT)**.

- **Swipe right** or tap **VOL +** → volume up
- **Swipe left** or tap **VOL −** → volume down
- **PLAY** button, double-tap, or User button → play / pause
- **MUTE** button or long-press → mute

USB-C talks to the computer as a HID media keyboard. If USB is unplugged, Bluetooth HID takes over.

Nothing runs on the computer. Plug in USB-C or pair Bluetooth, then swipe. The OS sees a normal media keyboard.

After 8 seconds without interaction, the display switches to a full-screen slideshow of seven pre-rendered images: two cars, two architecture scenes, a rose, cherry blossoms, and a 3D smiley-character group. The 368×448 RGB565 images are stored in the existing SPIFFS flash partition and streamed to the display in small row strips. Touch the display to return to the original volume-controller screen. The first touch only wakes the controls; subsequent swipes and button taps control volume as before.

---

## Inspection notes (this folder was empty)

There was no existing firmware in `touchvoliumecontroller`. Hardware details were taken from:

1. Official Makerfabs repo / wiki for **MTEA18FT**
2. Official `lib/Mylibrary/pin_config.h` and `example/GFX_FT3168_Image`
3. The working **SecureKey** project on this same board (`Documents/apps/SecureKey`)

| Item | Finding |
|------|---------|
| Framework | **Arduino** (Makerfabs examples + SecureKey). Not PlatformIO/ESP-IDF originally. This repo supports Arduino IDE and optional PlatformIO. |
| Board | ESP32-S3 R8, 16 MB flash, 8 MB OPI PSRAM — select **ESP32S3 Dev Module** |
| Display | SH8601, **368×448**, QSPI, **rotation 0** (origin top-left, +X right, +Y down) |
| Display API | `Arduino_ESP32QSPI` + `Arduino_SH8601` from Makerfabs **Arduino_GFX 1.3.7** (`Display_Brightness()`) |
| Touch IC | FT3168, I2C **0x38**, SDA=GPIO2, SCL=GPIO1, INT=GPIO13 |
| Official touch API | `Arduino_FT3x68` in Arduino_DriveBus (`TOUCH_COORDINATE_X/Y`) |
| API used here | Same FT6336-compatible registers over `Wire` (0x02 count, 0x03–0x06 point 1), as in SecureKey `02_TouchTest` — no DriveBus dependency |
| Touch range | Valid points are **0..367 × 0..447**; out-of-range reads are rejected |
| USB connector | **Native ESP32-S3 USB-C** (D− GPIO19, D+ GPIO20). **Not** a UART-bridge-only port. |
| USB HID | **Yes.** `USBHIDConsumerControl` (TinyUSB) in Arduino-ESP32 2.0.x |
| BLE HID | **Yes.** ESP32-S3 Bluetooth 5 + T-vK `BleKeyboard` on **NimBLE** |

### Pins (do not mix with other MaTouch models)

From official `pin_config.h`:

| Signal | GPIO |
|--------|------|
| LCD CS / SCLK / RST / EN | 4 / 5 / 40 / 9 |
| LCD SDIO0–3 | 7, 10, 11, 12 |
| I2C SDA / SCL | 2 / 1 |
| TP INT | 13 |

From the Makerfabs schematic / SecureKey netlist (not in the short official header):

| Signal | GPIO |
|--------|------|
| TP RST | 14 |
| WS2812 | 3 |
| User button | 8 |

This firmware is for **MTEA18FT only**. Pin numbers are from that board’s official `pin_config.h` plus the schematic extras above.

### Implementation plan (what was built)

1. Copy the official SH8601 QSPI init and `LCD_EN` power-on.
2. Read FT3168 the same way the working touch test does.
3. Treat the full screen as a swipe surface; classify horizontal-dominant thumb swipes.
4. Send HID Consumer Control Volume Inc/Dec/Mute.
5. Prefer USB when `tud_mounted()`, otherwise BLE.
6. Draw a large session % + thick bar + connection label. No software on the host.

---

## Files

| File | Role |
|------|------|
| `firmware/VolumeController/VolumeController.ino` | Setup/loop, LED, User button, USB safety window |
| `pin_config.h` | Official + schematic pins |
| `config.h` | Swipe distances, volume steps, cooldowns |
| `debug.h` | `VC_DEBUG` serial logging |
| `hid_interface.h` | C ABI between USB and BLE HID |
| `usb_hid_controller.cpp` | TinyUSB `USBHIDConsumerControl` |
| `ble_hid_controller.cpp` | NimBLE `BleKeyboard` media keys |
| `touch_handler.h/.cpp` | FT3168 poll, debounce, start/end/long-press |
| `gesture_handler.h/.cpp` | Thumb-tolerant swipe → step count |
| `volume_controller.h/.cpp` | HID dispatch + on-device session meter |
| `display_ui.h/.cpp` | AMOLED UI |
| `usb_build_check.h` | Compile fails unless USB-OTG + CDC are selected |
| `scripts/setup.sh` | Fetch GFX fork + patch BLE keyboard |
| `scripts/flash.sh` | Build/flash with TinyUSB locked in |
| `platformio.ini` | Optional CLI build |

USB and BLE stay in separate `.cpp` files because both libraries define colliding `KEY_*` macros.

### New dependencies

| Library | Version | Why |
|---------|---------|-----|
| esp32 Arduino core | **2.0.16** (not 3.x) | Board + TinyUSB HID |
| Makerfabs Arduino_GFX | **1.3.7 fork** | `Arduino_SH8601` |
| NimBLE-Arduino | **1.4.3** (not 2.x) | BLE stack that fits with USB HID |
| ESP32 BLE Keyboard (T-vK) | latest + patches | BLE HID Consumer Control |
| Adafruit NeoPixel | latest | On-board WS2812 |

---

## Build (Arduino IDE)

1. Install Arduino IDE 2.3.x.
2. Boards Manager URL:  
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. Install **esp32** core **2.0.16**.
4. Library Manager: **NimBLE-Arduino 1.4.3**, **Adafruit NeoPixel**.
5. From this repo:

```bash
chmod +x scripts/setup.sh
./scripts/setup.sh
```

6. Open `firmware/VolumeController/VolumeController.ino`.
7. Tools menu:

| Setting | Value |
|---------|-------|
| Board | ESP32S3 Dev Module |
| PSRAM | **OPI PSRAM** |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16M Flash (3MB APP / 9.9MB FATFS) |
| USB Mode | **USB-OTG (TinyUSB)** |
| USB CDC On Boot | **Enabled** |
| Upload Mode | UART0 / Hardware CDC |
| CPU Frequency | 240 MHz |
| Flash Mode | QIO 80 MHz |

Wrong USB Mode fails the compile (`usb_build_check.h`). Prefer:

```bash
./scripts/flash.sh
```

That script always uses USB-OTG (TinyUSB) + CDC so HID and Serial share the Type-C port.

### Build (arduino-cli)

```bash
./scripts/setup.sh
./scripts/flash.sh --no-upload
# or
arduino-cli compile --profile mtea18ft firmware/VolumeController
```

### Build (PlatformIO)

```bash
./scripts/setup.sh
pio run -e matouch-mtea18ft
pio run -e matouch-mtea18ft -t upload
```

---

## Browser installer

Same idea as SecureKey: open `index.html` over HTTP, click **Connect**, flash from Chrome/Edge/Brave.

```bash
cd /Users/kamaljit/Documents/apps/volumecontroller
python3 -m http.server 8080
```

Then open http://localhost:8080/ — `file://` will not work (Web Serial).
Click **Connect**, choose the ESP32-S3 serial port, and allow flashing. The installer reads all firmware and slideshow filesystem images in `web-firmware/` through `manifest.json`; keep that directory beside `index.html` when hosting the flasher.

---

## Flash (Arduino IDE)

1. Plug the MaTouch USB-C into a **data** port.
2. Select the serial port.
3. Click Upload.

If the port vanishes after a previous HID sketch:

1. Unplug.
2. Hold **BOOT**.
3. Plug in, keep holding BOOT.
4. Upload, then release BOOT.
5. Unplug and replug to run.

There is a 2 second window after boot before USB HID starts so the CDC port stays usable.

---

## USB HID usage

1. Connect USB-C to a data port.
2. Wait until the screen shows **USB CONNECTED**.
3. Swipe. The computer volume changes. No app, driver, or script.

---

## Bluetooth pairing

1. Unplug USB, or leave USB connected but watch the label (USB wins if the host has mounted HID).
2. On the computer: pair **MaTouch Volume Controller**.
3. When the screen shows **BT CONNECTED**, swipe.

If a phone/computer will not pair, re-run `scripts/setup.sh` so `setSecurityAuth(true, false, true)` (Just Works) is applied, then forget the device and pair again.

Reconnect: NimBLE re-advertises after disconnect. Pair once; later connections should come back automatically.

---

## Testing swipes

Hold the device and use a thumb on **any** part of the glass:

| Motion | Result |
|--------|--------|
| Short swipe right (~40–109 px) | +1 HID step |
| Medium swipe right (~110–199 px) | +3 HID steps |
| Long swipe right (≥200 px) | +5 HID steps |
| Same to the left | volume down |
| Diagonal ↗ or ↘ | still counts if horizontal travel dominates |
| Tap / tiny move | ignored |
| Mostly vertical | ignored |
| VOL − / VOL + buttons | 1 volume step |
| PLAY button | play / pause |
| MUTE button | mute |
| Double-tap anywhere | play / pause |
| Hold ~800 ms without sliding | mute |
| User button (SW2) | play / pause |

Tune distances and steps in `config.h`.

---

## Serial debug

115200 baud. Set `VC_DEBUG` to `0` in `config.h` to disable.

Logged events:

- touch start/end X,Y
- deltaX / deltaY, swipe vs ignored
- step count, session %, mute
- USB mount / BLE connect-disconnect
- active transport
- each HID command

Arduino IDE: Tools → Serial Monitor → 115200.

```bash
# after upload
pio device monitor -b 115200
# or
arduino-cli monitor -p <port> -c baudrate=115200
```

---

## Notes

- **No host software.** Media keys cannot read the computer’s volume. The big number is this device’s session meter (starts at 50%). The computer still changes for real.
- **USB HID:** Type-C is native ESP32-S3 USB. `scripts/flash.sh` and `usb_build_check.h` lock USB-OTG + CDC. If a port vanishes after a bad flash, use BOOT recovery above.
- **Connection priority:** USB HID first, then BLE.
- **Pins:** MTEA18FT only (`pin_config.h`).
