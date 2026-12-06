# Fade To Black Remaster

A modernized, cross-platform + in-browser remaster of Delphine Software's **Fade to Black (1995)**, built on top of Gregory Montoir's `f2bgl` engine reimplementation.

- **Play in Browser (GitHub Pages):** https://radogado.github.io/fade-to-black-remaster/
- **Pre-Built Downloads (macOS Universal DMG, Windows x64, Linux x64, WebAssembly):** https://github.com/radogado/fade-to-black-remaster/releases

> **Legal Notice:** This repository contains engine source code only and includes **zero copyrighted Delphine Software game assets**. You must supply your own legal PC DOS copy of *Fade to Black* (`DATA/`, `DELPHINE.INI`, `TRIGO.DAT`, etc.).

---

## Features

- **Unified OpenGL 3.3 Core / WebGL 2.0 Renderer**
  - Hor+ widescreen 3D projection with aspect-correct 2D/cutscene letterboxing & pillarboxing
  - Exact per-triangle geometric face normals (`Crisp Faceted Vector`), plus `Smooth Gouraud` and `Flat Unlit` modes (`F2`)
  - 4x MSAA anti-aliasing + subtle architectural depth shading on textured walls and floors
  - Up to 8 real-time dynamic point lights from blaster bolts, explosions, energy particles, and Conrad's shield
  - Live Field of View adjustment (`[` / `]`) and live 3D texture filter toggle (Crisp Pixel vs. Linear)
  - Cutscene / 2D video filter modes: `Crisp Pixel`, `Smooth Bilinear`, and `Retro CRT Scanlines`
- **Modern Controls, Haptics & Wall-Safe Camera**
  - 360° camera-relative WASD / Left-Stick exploration, combat strafing, mouse-look pointer lock, and twin-stick gamepad support with hot-plugging
  - **Auto-Draw Gun on Fire** when holstered (toggleable in `F10 → Controls`)
  - **Dual-Motor Gamepad Rumble / Haptics** (`SDL_GameControllerRumble` on Desktop + Web Gamepad API in Browser) for blaster recoil, shield deflections, body hits, and explosions
  - Instant `F3` toggle between **Modern** and **Classic Tank** controls
  - Multi-ray wall-safe follow camera with strict open-cell clamping and adjustable follow distance
  - Minimalist sci-fi combat crosshair when aiming in Modern mode
- **60 / 120 / 144+ FPS Decoupled Interpolation**
  - Canonical 20 Hz game logic decoupled from display-rate rendering
  - Object-local keyframe shift & vertex morph interpolation for smooth movement, turning, and animations
- **Portable SoundFont MIDI & Modding**
  - Built-in **TinySoundFont** General MIDI synthesizer (`TimGM6mb.sf2`) on Desktop and WebAssembly
  - External HD Texture overrides (`saves/mods/textures/tex_<key>.png`) with one-click texture dumping
  - Custom `.ogg` / `.wav` soundtrack overrides (`saves/mods/music/<track>.ogg`)
- **Quality of Life**
  - In-game **`F10` Options, Graphics & Keybinds Menu** (Dear ImGui) with persistent `remaster.cfg` and interactive keyboard/gamepad rebinding (`saves/controls.cfg`)
  - Animated HUD toast notifications for live toggles, saves, and checkpoints
  - Automatic cross-level **Auto-Save Checkpoints** on level transitions + 10 Quick Save slots (`F5` / `F9`)
  - Borderless fullscreen toggle (`F11` / `Alt+Enter` on Windows & Linux; `Ctrl+Cmd+F` on macOS)

---

## Building All Targets

### 1. Windows (x64)
Requires CMake, Ninja, and MinGW-w64 or Visual Studio (SDL2 and zlib are fetched automatically):
```powershell
.\scripts\build-desktop.ps1
```
Run with `.\scripts\play-full-game.bat` (full game with intro cinematics) or `.\scripts\play-quick-start.bat` (skip intro/menu and start immediately in Level 1). Both accept an optional game folder path argument (defaults to `%USERPROFILE%\Downloads\Fade_to_Black`).

### 2. macOS (Universal Apple Silicon `arm64` + Intel `x86_64` `.app` / `.dmg`)
Requires Xcode Command Line Tools (`xcode-select --install`) and CMake (`brew install cmake ninja`):
```bash
./scripts/build-macos.sh --universal --dmg
```
Produces a self-contained `build-macos/Fade To Black Remaster.app` and `build-macos/FadeToBlackRemaster-macOS.dmg` with bundled SoundFont and Retina HiDPI support. Double-clicking the `.app` automatically locates your `Fade_to_Black` folder (or opens a macOS folder picker).

### 3. Linux (x64)
```bash
sudo apt-get install -y cmake ninja-build libsdl2-dev zlib1g-dev libgl1-mesa-dev
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --parallel
```

### 4. WebAssembly (Browser / WebGL 2.0 + IndexedDB)
Requires Emscripten SDK (`emsdk`):
```powershell
.\scripts\build-web.ps1
.\scripts\serve-web.ps1
```
Then open `http://localhost:8080/` in Chrome, Edge, Firefox, or Safari. Drop your legal PC DOS `Fade_to_Black` folder or `.zip` archive onto the browser page (cached locally in IndexedDB).

### Automated Cloud Builds (GitHub Actions)
Push this repository to GitHub and `.github/workflows/build-release.yml` automatically builds and uploads downloadable release artifacts for **macOS Universal (`.dmg`)**, **Windows x64 (`.exe`)**, **Linux x64**, and **WebAssembly**.

---

## Default Controls

| Input | Action |
|---|---|
| `WASD` / Left Stick | Move / Strafe (Camera-Relative in Modern Mode) |
| Mouse / Right Stick | Look & Aim (Click canvas/window for Pointer Lock) |
| `LMB` / `RT` / `Ctrl` | Shoot (Auto-Draws & Auto-Reloads) |
| `RMB` / `LT` / `F` / `Alt` | Draw / Holster Weapon |
| `E` / `Space` | Activate / Interact |
| `J` / `I` / `U` / `R` | Jump / Inventory / Use / Reload |
| `F10` | Remaster Options & Graphics Menu |
| `F1` / `F2` / `F3` | Toggle Fog / Cycle Shading / Toggle Modern vs Classic |
| `[` / `]` | Adjust Field of View |
| `F5` / `F9` / `+` `-` | Quick Save / Quick Load / Change Save Slot |
| `F11` / `Alt+Enter` / `Ctrl+Cmd+F` | Toggle Fullscreen |
| `Esc` | Original 3D Save/Load Menu (or release pointer lock) |
