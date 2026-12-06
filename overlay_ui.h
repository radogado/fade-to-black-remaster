/*
 * Fade To Black Remaster — Dear ImGui HUD Toasts & F10 Options Menu
 * Cross-platform: OpenGL 3.3 Core (Desktop) & WebGL 2.0 / GLES 3.0 (Emscripten)
 */

#ifndef OVERLAY_UI_H__
#define OVERLAY_UI_H__

#include <SDL.h>
#include "stub.h"

struct OverlayHostCallbacks {
	void (*formatKeyboardBinding)(int keyCode, char *buf, int bufSize);
	void (*formatGamepadBinding)(int keyCode, char *buf, int bufSize);
	void (*rebindKeyboard)(int keyCode, int sdlScancode);
	void (*rebindGamepad)(int keyCode, int sdlControllerButton);
	void (*resetKeybinds)();
	void (*testRumble)();
	const char *(*getControllerName)();
};

struct OverlayUI {
	bool init(SDL_Window *window, SDL_GLContext glContext);
	void shutdown();

	// Feed every SDL event here; returns true if the menu wants to consume input.
	bool processEvent(const SDL_Event *ev);

	void setMenuOpen(bool open);
	void toggleMenu();
	bool isMenuOpen() const;
	bool isCapturingInput() const;

	void pushToast(const char *text, int kind = kToastInfo, float durationSec = 2.6f);

	// Draws active toasts and (if open) the F10 Options menu.
	// Updates saveSlot if the user picks a different Quick Save slot.
	// Sets outRequestQuit / outToggleFullscreen on Desktop button clicks.
	void render(GameStub *stub, int &saveSlot, float deltaSec, bool isFullscreen, bool *outToggleFullscreen, bool *outRequestQuit, const OverlayHostCallbacks *host = nullptr);
};

#endif // OVERLAY_UI_H__
