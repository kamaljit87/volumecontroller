#!/usr/bin/env bash
# One-shot: push this computer's local clock to the MaTouch over USB CDC.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
exec python3 "$ROOT/scripts/auto_sync_time.py" "$@"
