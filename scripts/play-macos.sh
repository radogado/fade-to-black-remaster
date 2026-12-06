#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP_BIN="$ROOT/build-macos/Fade To Black Remaster.app/Contents/MacOS/Fade To Black Remaster"

if [ ! -x "$APP_BIN" ]; then
  echo "macOS bundle not built yet. Run ./scripts/build-macos.sh first." >&2
  exit 1
fi

exec "$APP_BIN" "$@"
