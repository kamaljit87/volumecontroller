#!/usr/bin/env python3
"""Send this computer's local time to the MaTouch over USB CDC or BLE."""

import glob
import os
import re
import subprocess
import sys
import time
from datetime import datetime

MARKERS = ("MaTouch", "MTEA18FT", "Volume Controller")


def host_line():
    return datetime.now().strftime("L%Y-%m-%d %H:%M:%S\n")


def ioreg_named_ports():
    try:
        text = subprocess.check_output(["ioreg", "-l"], text=True, errors="replace")
    except (OSError, subprocess.CalledProcessError):
        return []
    found = []
    for match in re.finditer(r'"IOCalloutDevice"\s*=\s*"([^"]+)"', text):
        path = match.group(1)
        ctx = text[max(0, match.start() - 3000) : match.end() + 400]
        if any(marker in ctx for marker in MARKERS):
            found.append(path)
    return found


def candidate_ports():
    named = [p for p in ioreg_named_ports() if os.path.exists(p)]
    if named:
        return named
    return sorted(
        glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/cu.wchusbserial*")
    )


def send_usb(path):
    line = host_line().encode("ascii")
    with open(path, "wb", buffering=0) as port:
        time.sleep(0.05)
        port.write(line)


def ble_helper_path():
    here = os.path.dirname(os.path.abspath(__file__))
    for path in (
        os.path.join(here, "ble_sync_time"),
        os.path.join(here, "ble_sync_time.swift"),
    ):
        if os.path.isfile(path):
            return path
    return ""


def send_ble():
    helper = ble_helper_path()
    if not helper:
        return False
    line = host_line().strip()
    cmd = [helper, line]
    if helper.endswith(".swift"):
        cmd = ["swift", helper, line]
    try:
        result = subprocess.run(cmd, timeout=10, capture_output=True)
        return result.returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        return False


def main():
    quiet = "--quiet" in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    ports = args or candidate_ports()

    for path in ports:
        try:
            send_usb(path)
            if not quiet:
                print("Synced clock from this computer (%s) via USB %s" % (
                    host_line().strip()[1:], path))
            return 0
        except OSError:
            continue

    if send_ble():
        if not quiet:
            print("Synced clock from this computer (%s) via Bluetooth" % (
                host_line().strip()[1:],))
        return 0

    if not quiet:
        print("Could not sync time over USB or Bluetooth.")
    return 0 if quiet else 1


if __name__ == "__main__":
    sys.exit(main())
