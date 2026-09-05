#!/usr/bin/env bash
# Install a silent macOS LaunchAgent that copies this computer's clock
# to the MaTouch whenever it is on USB-C. HID cannot read host time.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LABEL="com.matouch.volumecontroller.timesync"
SUPPORT="$HOME/Library/Application Support/MaTouchVolumeController"
AGENT_DIR="$HOME/Library/LaunchAgents"
PLIST="$AGENT_DIR/${LABEL}.plist"
SCRIPT="$SUPPORT/auto_sync_time.py"
UID_NUM="$(id -u)"

mkdir -p "$SUPPORT" "$AGENT_DIR"
cp "$ROOT/scripts/auto_sync_time.py" "$SCRIPT"
chmod 755 "$SCRIPT"

HELPER_SRC="$ROOT/scripts/ble_sync_time.swift"
HELPER_PLIST="$ROOT/scripts/ble_sync_time_Info.plist"
HELPER_BIN="$SUPPORT/ble_sync_time"
if command -v swiftc >/dev/null 2>&1 && [ -f "$HELPER_SRC" ]; then
  if swiftc -O \
      -Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist -Xlinker "$HELPER_PLIST" \
      -o "$HELPER_BIN" "$HELPER_SRC" >/dev/null 2>&1; then
    chmod 755 "$HELPER_BIN"
    echo "Bluetooth clock helper installed."
  else
    cp "$HELPER_SRC" "$SUPPORT/ble_sync_time.swift"
    echo "Bluetooth clock helper will run via swift (install Xcode CLT for a faster binary)."
  fi
else
  cp "$HELPER_SRC" "$SUPPORT/ble_sync_time.swift" 2>/dev/null || true
fi

cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key>
  <string>${LABEL}</string>
  <key>ProgramArguments</key>
  <array>
    <string>/usr/bin/python3</string>
    <string>${SCRIPT}</string>
    <string>--quiet</string>
  </array>
  <key>RunAtLoad</key>
  <true/>
  <key>StartInterval</key>
  <integer>20</integer>
  <key>StandardOutPath</key>
  <string>/dev/null</string>
  <key>StandardErrorPath</key>
  <string>/dev/null</string>
</dict>
</plist>
EOF

launchctl bootout "gui/${UID_NUM}/${LABEL}" >/dev/null 2>&1 || true
launchctl unload "$PLIST" >/dev/null 2>&1 || true
if ! launchctl bootstrap "gui/${UID_NUM}" "$PLIST" >/dev/null 2>&1; then
  launchctl load -w "$PLIST" >/dev/null 2>&1 || true
fi

echo "Automatic clock sync is on over USB-C and Bluetooth."
