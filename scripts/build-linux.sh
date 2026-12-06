#!/usr/bin/env bash
# Build native Linux x64 executable
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/build-linux"

SF2="$ROOT/assets/soundfont.sf2"
if [ ! -f "$SF2" ]; then
  echo "Downloading TimGM6mb.sf2 General MIDI SoundFont..."
  mkdir -p "$ROOT/assets"
  curl -L --fail -o "$SF2" \
    "https://raw.githubusercontent.com/deepin-community/timgm6mb-soundfont/master/TimGM6mb.sf2"
fi

GEN_ARGS=()
if command -v ninja >/dev/null 2>&1; then
  GEN_ARGS=(-G Ninja)
fi

cmake -S "$ROOT" -B "$BUILD_DIR" "${GEN_ARGS[@]}" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --parallel
cp -f "$SF2" "$BUILD_DIR/soundfont.sf2"

echo "Linux build ready: $BUILD_DIR/f2b-remaster"
