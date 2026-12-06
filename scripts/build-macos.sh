#!/usr/bin/env bash
# Build native macOS .app bundle (and optional Universal arm64+x86_64 + .dmg installer)
# Requirements on macOS: Xcode Command Line Tools (`xcode-select --install`) and CMake (`brew install cmake ninja`)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/build-macos"
UNIVERSAL=OFF
MAKE_DMG=0

for arg in "$@"; do
  case "$arg" in
    --universal) UNIVERSAL=ON ;;
    --dmg)       MAKE_DMG=1 ;;
    -h|--help)
      echo "Usage: $0 [--universal] [--dmg]"
      echo "  --universal   Build Universal binary (Apple Silicon arm64 + Intel x86_64)"
      echo "  --dmg         Package FadeToBlackRemaster-macOS.dmg with Applications shortcut"
      exit 0
      ;;
  esac
done

# Download TimGM6mb General MIDI SoundFont if not already present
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

# Force static SDL2 from FetchContent so the .app bundle has zero Homebrew dylib dependencies
cmake -S "$ROOT" -B "$BUILD_DIR" "${GEN_ARGS[@]}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DF2B_MACOS_BUNDLE=ON \
  -DF2B_MACOS_UNIVERSAL="$UNIVERSAL" \
  -DCMAKE_DISABLE_FIND_PACKAGE_SDL2=ON

cmake --build "$BUILD_DIR" --parallel

APP_PATH="$BUILD_DIR/Fade To Black Remaster.app"
echo ""
echo "macOS app bundle ready: $APP_PATH"
file "$APP_PATH/Contents/MacOS/Fade To Black Remaster"

# Ad-hoc sign so Apple Silicon macOS runs it cleanly without Gatekeeper code-signature rejection
codesign --force --deep --sign - "$APP_PATH" 2>/dev/null || true

if [ "$MAKE_DMG" -eq 1 ]; then
  DMG_STAGE="$BUILD_DIR/dmg-stage"
  DMG_OUT="$BUILD_DIR/FadeToBlackRemaster-macOS.dmg"
  rm -rf "$DMG_STAGE" "$DMG_OUT"
  mkdir -p "$DMG_STAGE"
  cp -R "$APP_PATH" "$DMG_STAGE/"
  ln -s /Applications "$DMG_STAGE/Applications"
  hdiutil create -volname "Fade To Black Remaster" -srcfolder "$DMG_STAGE" -ov -format UDZO "$DMG_OUT"
  rm -rf "$DMG_STAGE"
  echo "macOS DMG ready: $DMG_OUT"
fi
