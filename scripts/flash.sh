#!/usr/bin/env bash
# Always build and flash with USB-OTG (TinyUSB) + CDC.
# Do not use Hardware CDC and JTAG — HID will not enumerate.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SKETCH="$ROOT/firmware/VolumeController"
FQBN="esp32:esp32:esp32s3:PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,FlashSize=16M,USBMode=default,CDCOnBoot=cdc"
export ARDUINO_DIRECTORIES_USER="${ARDUINO_DIRECTORIES_USER:-$HOME/Documents/Arduino}"

if ! command -v arduino-cli >/dev/null 2>&1; then
  echo "arduino-cli not found. Install it or use Arduino IDE with USB Mode = USB-OTG (TinyUSB)."
  exit 1
fi

# Stamp the idle clock with this machine's local time so incremental
# compiles cannot leave __TIME__ several minutes behind.
BUILD_DATE="$(LC_ALL=C date '+%b %e %Y')"
BUILD_TIME="$(LC_ALL=C date '+%H:%M:%S')"
cat > "$SKETCH/build_time.h" <<EOF
#pragma once
#define BUILD_DATE "${BUILD_DATE}"
#define BUILD_TIME "${BUILD_TIME}"
EOF
echo "Clock stamp ${BUILD_DATE} ${BUILD_TIME}"
"$ROOT/scripts/install_auto_time_sync.sh" || true

echo "Compiling with TinyUSB HID + CDC..."
arduino-cli compile --fqbn "$FQBN" --output-dir "$ROOT/build" "$SKETCH"

if [ "${1:-}" = "--no-upload" ]; then
  echo "Build only. Firmware is in $ROOT/build"
  exit 0
fi

PORT="${1:-}"
if [ -z "$PORT" ]; then
  PORT="$(arduino-cli board list 2>/dev/null | awk '/esp32|USB|usbmodem|wchusb|SLAB/{print $1; exit}')"
fi
if [ -z "$PORT" ]; then
  echo "No serial port found. Plug USB-C in, or: $0 /dev/cu.usbmodemXXXX"
  echo "If the port is missing: hold BOOT, plug in, then rerun."
  exit 1
fi

echo "Uploading to $PORT ..."
arduino-cli upload --fqbn "$FQBN" -p "$PORT" "$SKETCH"
echo "Done. Unplug/replug if the serial port does not reappear."
"$ROOT/scripts/sync_time.sh" "$PORT" || true
