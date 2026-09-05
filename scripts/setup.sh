#!/usr/bin/env bash
# Download the Makerfabs SH8601 GFX fork and patch ESP32 BLE Keyboard
# so this project can build from Arduino IDE or PlatformIO.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LIB_DIR="$ROOT/libraries"
ARDUINO_LIB="${HOME}/Documents/Arduino/libraries"

mkdir -p "$LIB_DIR"
cd "$LIB_DIR"

if [ ! -d Arduino_GFX ]; then
  echo "Fetching Makerfabs Arduino_GFX 1.3.7 (SH8601 + Display_Brightness)..."
  rm -rf mf-tmp
  git clone --depth 1 --filter=blob:none --sparse \
    https://github.com/Makerfabs/MaTouch-ESP32-S3-AMOLED-with-Touch-1.8-FT3168.git \
    mf-tmp
  git -C mf-tmp sparse-checkout set "lib/Arduino_GFX-1.3.7"
  cp -R mf-tmp/lib/Arduino_GFX-1.3.7 Arduino_GFX
  rm -rf mf-tmp
else
  echo "Arduino_GFX already present."
fi

if [ ! -d ESP32_BLE_Keyboard ]; then
  echo "Fetching ESP32 BLE Keyboard..."
  git clone --depth 1 https://github.com/T-vK/ESP32-BLE-Keyboard.git ESP32_BLE_Keyboard
else
  echo "ESP32_BLE_Keyboard already present."
fi

HDR="$(find ESP32_BLE_Keyboard -name BleKeyboard.h | head -1)"
SRC="$(find ESP32_BLE_Keyboard -name BleKeyboard.cpp | head -1)"
if [ -n "$HDR" ]; then
  # Enable NimBLE so BLE HID can coexist with native USB TinyUSB.
  if grep -q '^[[:space:]]*//[[:space:]]*#define USE_NIMBLE' "$HDR"; then
    sed -i.bak 's|^[[:space:]]*//[[:space:]]*#define USE_NIMBLE|#define USE_NIMBLE|' "$HDR"
    rm -f "${HDR}.bak"
  elif ! grep -q '^#define USE_NIMBLE' "$HDR"; then
    # insert after include guard / first line
    awk 'NR==1{print; print "#define USE_NIMBLE"; next}1' "$HDR" > "${HDR}.tmp"
    mv "${HDR}.tmp" "$HDR"
  fi
fi
if [ -n "$SRC" ]; then
  # Just Works pairing (Mac/iOS/Windows). MITM-required pairing often fails silently.
  sed -i.bak 's|setSecurityAuth(true, true, true)|setSecurityAuth(true, false, true)|' "$SRC"
  # Full BLE name (library used to truncate to 15 chars).
  sed -i.bak 's|deviceName(std::string(deviceName).substr(0, 15))|deviceName(deviceName)|' "$SRC"
  sed -i.bak 's|deviceManufacturer(std::string(deviceManufacturer).substr(0,15))|deviceManufacturer(deviceManufacturer)|' "$SRC"
  # Do not delete the keyboard object when the NimBLE server is torn down.
  sed -i.bak 's|pServer->setCallbacks(this);|pServer->setCallbacks(this, false);|' "$SRC"
  sed -i.bak 's|advertising->setScanResponse(false);|advertising->setScanResponse(true);|' "$SRC"
  rm -f "${SRC}.bak"
fi

echo "Linking into ${ARDUINO_LIB} (Arduino IDE)..."
mkdir -p "$ARDUINO_LIB"
for name in Arduino_GFX ESP32_BLE_Keyboard; do
  dest="${ARDUINO_LIB}/${name}"
  if [ -e "$dest" ] && [ ! -L "$dest" ]; then
    echo "  skip ${name}: ${dest} already exists (not a symlink)"
  else
    ln -sfn "${LIB_DIR}/${name}" "$dest"
    echo "  linked ${name}"
  fi
done

"$ROOT/scripts/install_auto_time_sync.sh" || true

echo
echo "Also install from Arduino Library Manager (exact versions):"
echo "  - esp32 board package  2.0.16  (Boards Manager, NOT 3.x)"
echo "  - NimBLE-Arduino       1.4.3   (NOT 2.x)"
echo "  - Adafruit NeoPixel    latest"
echo
echo "Done."
