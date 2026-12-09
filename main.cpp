/*
 * Fade To Black engine rewrite - Cross-Platform Desktop & Emscripten WebAssembly Entry Point
 */

#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <filesystem>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif
#include "gl_funcs.h"
#include "overlay_ui.h"
#include "stub.h"

const char *g_caption = "Fade To Black Remaster (GL3.3 / WebGL2)";

#ifndef __EMSCRIPTEN__
static const char *kIconBmp = "icon.bmp";
#endif
static float gAspectRatio = 16.0f / 9.0f;

static const int kDefaultW = 1280;
static const int kDefaultH = 720;

static int gWindowW = kDefaultW;
static int gWindowH = kDefaultH;
static int gDrawableW = kDefaultW;
static int gDrawableH = kDefaultH;
static float _aspectRatio[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

static int gSaveSlot = 1;
static const uint32_t kTickDuration = 50; // Canonical 20 Hz simulation tick

static const char *kControlsCfg = "controls.cfg";
static const int kJoystickDefaultIndex = 0;
static const int kJoystickCommitValue = 16384;

static const int kJoystickMapSize = 8;
static int gJoystickMap[kJoystickMapSize];

static const int kGamepadMapSize = SDL_CONTROLLER_BUTTON_MAX;
static int gGamepadMap[kGamepadMapSize];

static const int gKeyScancodeMapSize = 512;
static int gKeyScancodeMap[gKeyScancodeMapSize];

struct AppState {
	GameStub *stub = nullptr;
	SDL_Window *window = nullptr;
	SDL_GLContext glcontext = nullptr;
	SDL_Joystick *joystick = nullptr;
	SDL_GameController *controller = nullptr;
	SDL_Haptic *haptic = nullptr;
	OverlayUI overlay;
	bool prevMenuOpen = false;
	bool fullscreen = false;
	float mouseSensitivity = 1.0f;
	float stickSensitivity = 1.0f;
	bool gamepadRumble = true;
	int rumbleStrength = 80;
	bool quitGame = false;
	bool paused = false;
	bool running = false;
	bool pointerLocked = false;
	bool rightMouseDrag = false;
	float gpLeftX = 0.0f;
	float gpLeftY = 0.0f;
	float gpRightX = 0.0f;
	float gpRightY = 0.0f;
	bool gpRTriggerDown = false;
	bool gpLTriggerDown = false;
	uint64_t lastFrameMs = 0;
	double tickAccumMs = 0.0;
};

static AppState gApp;

static const struct {
	const char *keyword;
	int keyMapping;
} kControlMappings[] = {
	{ "gun_mode", kKeyCodeAlt },
	{ "shoot", kKeyCodeCtrl },
	{ "walk", kKeyCodeShift },
	{ "activate", kKeyCodeSpace },
	{ "reload_gun", kKeyCodeReturn },
	{ "change_inventory", kKeyCodeTab },
	{ "escape", kKeyCodeEscape },
	{ "inventory", kKeyCodeI },
	{ "jump", kKeyCodeJ },
	{ "use", kKeyCodeU },
	{ "item1", kKeyCode1 },
	{ "item2", kKeyCode2 },
	{ "item3", kKeyCode3 },
	{ "item4", kKeyCode4 },
	{ "item5", kKeyCode5 },
	{ "foot_step", kKeyCodePageUp },
	{ "back_step", kKeyCodePageDown },
	{ 0, -1 }
};

static const struct {
	const char *name;
	int code;
} kGamepadButtons[] = {
	{ "back", SDL_CONTROLLER_BUTTON_BACK },
	{ "guide", SDL_CONTROLLER_BUTTON_GUIDE },
	{ "start", SDL_CONTROLLER_BUTTON_START },
	{ "leftstick", SDL_CONTROLLER_BUTTON_LEFTSTICK },
	{ "leftshoulder", SDL_CONTROLLER_BUTTON_LEFTSHOULDER },
	{ "rightstick", SDL_CONTROLLER_BUTTON_RIGHTSTICK },
	{ "rightshoulder", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER },
	{ "a", SDL_CONTROLLER_BUTTON_A },
	{ "b", SDL_CONTROLLER_BUTTON_B },
	{ "x", SDL_CONTROLLER_BUTTON_X },
	{ "y", SDL_CONTROLLER_BUTTON_Y },
	{ 0, -1 }
};

static const char *keywordForKeyCode(int keyCode) {
	for (int i = 0; kControlMappings[i].keyword; ++i) {
		if (kControlMappings[i].keyMapping == keyCode) {
			return kControlMappings[i].keyword;
		}
	}
	return nullptr;
}

static const char *nameForGamepadButton(int button) {
	for (int i = 0; kGamepadButtons[i].name; ++i) {
		if (kGamepadButtons[i].code == button) {
			return kGamepadButtons[i].name;
		}
	}
	return nullptr;
}

static int readKeyMap(FILE *fp) {
	static const char *kKeyboardScancode = "keyboard.scancode.";
	static const char *kGamepadButton = "gamepad.button.";
	static const char *kJoystickButton = "joystick.button.";
	int lineNumber = 0;
	int mappingCount = 0;
	char buf[256];
	while (fgets(buf, sizeof(buf), fp)) {
		++lineNumber;
		if (buf[0] == '#') {
			continue;
		}
		const char *p = strchr(buf, '=');
		if (p) {
			++p;
			while (*p && isspace((unsigned char)*p)) {
				++p;
			}
			int keyMapping = -1;
			if (*p) {
				for (int i = 0; kControlMappings[i].keyword; ++i) {
					if (strncmp(p, kControlMappings[i].keyword, strlen(kControlMappings[i].keyword)) == 0) {
						keyMapping = kControlMappings[i].keyMapping;
						break;
					}
				}
			}
			if (keyMapping == -1) {
				fprintf(stderr, "Unknown key mapping '%s' (line %d)\n", p, lineNumber);
				continue;
			}
			if (strncmp(buf, kKeyboardScancode, strlen(kKeyboardScancode)) == 0) {
				int scancode = atoi(buf + strlen(kKeyboardScancode));
				if (scancode >= 0 && scancode < gKeyScancodeMapSize) {
					gKeyScancodeMap[scancode] = keyMapping;
					++mappingCount;
				}
			} else if (strncmp(buf, kGamepadButton, strlen(kGamepadButton)) == 0) {
				const char *name = buf + strlen(kGamepadButton);
				for (int i = 0; kGamepadButtons[i].name; ++i) {
					if (strncmp(name, kGamepadButtons[i].name, strlen(kGamepadButtons[i].name)) == 0) {
						int button = kGamepadButtons[i].code;
						if (button >= 0 && button < kGamepadMapSize) {
							gGamepadMap[button] = keyMapping;
							++mappingCount;
						}
						break;
					}
				}
			} else if (strncmp(buf, kJoystickButton, strlen(kJoystickButton)) == 0) {
				int button = atoi(buf + strlen(kJoystickButton));
				if (button >= 0 && button < kJoystickMapSize) {
					gJoystickMap[button] = keyMapping;
					++mappingCount;
				}
			}
		}
	}
	return mappingCount;
}

static void applyDefaultKeyMap() {
	memset(gKeyScancodeMap, 0, sizeof(gKeyScancodeMap));
	memset(gGamepadMap, 0, sizeof(gGamepadMap));
	memset(gJoystickMap, 0, sizeof(gJoystickMap));

	// Arrow keys + modern WASD
	gKeyScancodeMap[SDL_SCANCODE_LEFT]   = kKeyCodeLeft;
	gKeyScancodeMap[SDL_SCANCODE_RIGHT]  = kKeyCodeRight;
	gKeyScancodeMap[SDL_SCANCODE_UP]     = kKeyCodeUp;
	gKeyScancodeMap[SDL_SCANCODE_DOWN]   = kKeyCodeDown;
	gKeyScancodeMap[SDL_SCANCODE_A]      = kKeyCodeLeft;
	gKeyScancodeMap[SDL_SCANCODE_D]      = kKeyCodeRight;
	gKeyScancodeMap[SDL_SCANCODE_W]      = kKeyCodeUp;
	gKeyScancodeMap[SDL_SCANCODE_S]      = kKeyCodeDown;

	// Gamepad D-pad
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_UP]    = kKeyCodeUp;
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_DOWN]  = kKeyCodeDown;
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_LEFT]  = kKeyCodeLeft;
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = kKeyCodeRight;

	// Default modern + classic keyboard controls
	gKeyScancodeMap[SDL_SCANCODE_LALT]     = kKeyCodeAlt;
	gKeyScancodeMap[SDL_SCANCODE_RALT]     = kKeyCodeAlt;
	gKeyScancodeMap[SDL_SCANCODE_F]        = kKeyCodeAlt;    // Toggle gun
	gKeyScancodeMap[SDL_SCANCODE_V]        = kKeyCodeAlt;
	gKeyScancodeMap[SDL_SCANCODE_LSHIFT]   = kKeyCodeShift;  // Walk / step
	gKeyScancodeMap[SDL_SCANCODE_RSHIFT]   = kKeyCodeShift;
	gKeyScancodeMap[SDL_SCANCODE_LCTRL]    = kKeyCodeCtrl;   // Shoot
	gKeyScancodeMap[SDL_SCANCODE_RCTRL]    = kKeyCodeCtrl;
	gKeyScancodeMap[SDL_SCANCODE_B]        = kKeyCodeCtrl;
	gKeyScancodeMap[SDL_SCANCODE_SPACE]    = kKeyCodeSpace;  // Activate / shoot
	gKeyScancodeMap[SDL_SCANCODE_E]        = kKeyCodeSpace;  // Activate
	gKeyScancodeMap[SDL_SCANCODE_RETURN]   = kKeyCodeReturn; // Reload
	gKeyScancodeMap[SDL_SCANCODE_R]        = kKeyCodeReturn; // Reload
	gKeyScancodeMap[SDL_SCANCODE_TAB]      = kKeyCodeTab;
	gKeyScancodeMap[SDL_SCANCODE_ESCAPE]   = kKeyCodeEscape;
	gKeyScancodeMap[SDL_SCANCODE_I]        = kKeyCodeI;
	gKeyScancodeMap[SDL_SCANCODE_J]        = kKeyCodeJ;
	gKeyScancodeMap[SDL_SCANCODE_U]        = kKeyCodeU;
	gKeyScancodeMap[SDL_SCANCODE_H]        = kKeyCodeFarNear;
	gKeyScancodeMap[SDL_SCANCODE_K]        = kKeyCodeFarNear;
	gKeyScancodeMap[SDL_SCANCODE_PAGEUP]   = kKeyCodePageUp;
	gKeyScancodeMap[SDL_SCANCODE_PAGEDOWN] = kKeyCodePageDown;
	for (int i = 0; i < 5; ++i) {
		gKeyScancodeMap[SDL_SCANCODE_1 + i] = kKeyCode1 + i;
	}

	// Joystick buttons
	gJoystickMap[0] = kKeyCodeAlt;
	gJoystickMap[1] = kKeyCodeShift;
	gJoystickMap[2] = kKeyCodeCtrl;
	gJoystickMap[3] = kKeyCodeSpace;
	gJoystickMap[4] = kKeyCodeI;
	gJoystickMap[5] = kKeyCodeJ;
	gJoystickMap[6] = kKeyCodeU;
	gJoystickMap[7] = kKeyCodeReturn;

	// GameController buttons
	gGamepadMap[SDL_CONTROLLER_BUTTON_A] = kKeyCodeAlt;
	gGamepadMap[SDL_CONTROLLER_BUTTON_B] = kKeyCodeSpace;
	gGamepadMap[SDL_CONTROLLER_BUTTON_X] = kKeyCodeCtrl;
	gGamepadMap[SDL_CONTROLLER_BUTTON_Y] = kKeyCodeU;
	gGamepadMap[SDL_CONTROLLER_BUTTON_BACK]  = kKeyCodeEscape;
	gGamepadMap[SDL_CONTROLLER_BUTTON_GUIDE] = kKeyCodeI;
	gGamepadMap[SDL_CONTROLLER_BUTTON_START] = kKeyCodeI;
	gGamepadMap[SDL_CONTROLLER_BUTTON_LEFTSTICK]     = kKeyCodeJ;
	gGamepadMap[SDL_CONTROLLER_BUTTON_LEFTSHOULDER]  = kKeyCodeJ;
	gGamepadMap[SDL_CONTROLLER_BUTTON_RIGHTSTICK]    = kKeyCodeShift;
	gGamepadMap[SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = kKeyCodeShift;
}

static void syncBrowserSaves();

static void saveControlsCfg() {
	if (!gApp.stub) return;
	const char *saveDir = gApp.stub->getSavePath();
	if (!saveDir || !saveDir[0]) return;
	std::error_code ec;
	std::filesystem::create_directories(saveDir, ec);
	std::string path = std::string(saveDir) + "/" + kControlsCfg;
	FILE *fp = fopen(path.c_str(), "wb");
	if (!fp) return;
	fprintf(fp, "# Fade To Black Remaster controls configuration (auto-saved via F10 -> Keybinds)\n\n");
	for (int sc = 0; sc < gKeyScancodeMapSize; ++sc) {
		const char *kw = keywordForKeyCode(gKeyScancodeMap[sc]);
		if (kw) {
			fprintf(fp, "keyboard.scancode.%d = %s\n", sc, kw);
		}
	}
	fprintf(fp, "\n");
	for (int btn = 0; btn < kGamepadMapSize; ++btn) {
		const char *bname = nameForGamepadButton(btn);
		const char *kw = keywordForKeyCode(gGamepadMap[btn]);
		if (bname && kw) {
			fprintf(fp, "gamepad.button.%s = %s\n", bname, kw);
		}
	}
	fprintf(fp, "\n");
	for (int jb = 0; jb < kJoystickMapSize; ++jb) {
		const char *kw = keywordForKeyCode(gJoystickMap[jb]);
		if (kw) {
			fprintf(fp, "joystick.button.%d = %s\n", jb, kw);
		}
	}
	fclose(fp);
	syncBrowserSaves();
}

static void setupKeyMap() {
	memset(gKeyScancodeMap, 0, sizeof(gKeyScancodeMap));
	memset(gGamepadMap, 0, sizeof(gGamepadMap));
	memset(gJoystickMap, 0, sizeof(gJoystickMap));

	// Movement & camera distance keys always wired as baseline
	gKeyScancodeMap[SDL_SCANCODE_LEFT]   = kKeyCodeLeft;
	gKeyScancodeMap[SDL_SCANCODE_RIGHT]  = kKeyCodeRight;
	gKeyScancodeMap[SDL_SCANCODE_UP]     = kKeyCodeUp;
	gKeyScancodeMap[SDL_SCANCODE_DOWN]   = kKeyCodeDown;
	gKeyScancodeMap[SDL_SCANCODE_A]      = kKeyCodeLeft;
	gKeyScancodeMap[SDL_SCANCODE_D]      = kKeyCodeRight;
	gKeyScancodeMap[SDL_SCANCODE_W]      = kKeyCodeUp;
	gKeyScancodeMap[SDL_SCANCODE_S]      = kKeyCodeDown;
	gKeyScancodeMap[SDL_SCANCODE_H]      = kKeyCodeFarNear;
	gKeyScancodeMap[SDL_SCANCODE_K]      = kKeyCodeFarNear;

	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_UP]    = kKeyCodeUp;
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_DOWN]  = kKeyCodeDown;
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_LEFT]  = kKeyCodeLeft;
	gGamepadMap[SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = kKeyCodeRight;

	FILE *fp = nullptr;
	if (gApp.stub) {
		const char *saveDir = gApp.stub->getSavePath();
		if (saveDir && saveDir[0]) {
			std::string userCfg = std::string(saveDir) + "/" + kControlsCfg;
			fp = fopen(userCfg.c_str(), "rb");
		}
	}
	if (!fp) {
		fp = fopen(kControlsCfg, "rb");
	}
#ifndef __EMSCRIPTEN__
	if (!fp) {
		char *base = SDL_GetBasePath();
		if (base) {
			std::string cfgPath = std::string(base) + kControlsCfg;
			SDL_free(base);
			fp = fopen(cfgPath.c_str(), "rb");
		}
	}
#endif
	if (fp) {
		const int mappingCount = readKeyMap(fp);
		fclose(fp);
		if (mappingCount != 0) {
			return;
		}
	}

	applyDefaultKeyMap();
}

static void playControllerRumble(AppState *app, float lowFreq, float highFreq, int durationMs) {
	if (!app || !app->gamepadRumble || app->rumbleStrength <= 0 || durationMs <= 0) {
		return;
	}
	const float scale = (float)app->rumbleStrength / 100.0f;
	float lf = lowFreq * scale;
	float hf = highFreq * scale;
	if (lf < 0.0f) lf = 0.0f;
	if (lf > 1.0f) lf = 1.0f;
	if (hf < 0.0f) hf = 0.0f;
	if (hf > 1.0f) hf = 1.0f;

#ifdef __EMSCRIPTEN__
	EM_ASM({
		try {
			if (navigator.getGamepads) {
				var pads = navigator.getGamepads();
				for (var i = 0; i < pads.length; ++i) {
					var p = pads[i];
					if (p && p.vibrationActuator && p.vibrationActuator.playEffect) {
						p.vibrationActuator.playEffect("dual-rumble", {
							startDelay: 0,
							duration: $2,
							weakMagnitude: $1,
							strongMagnitude: $0
						});
					}
				}
			}
		} catch (e) {}
	}, (double)lf, (double)hf, durationMs);
#else
	bool rumbled = false;
	if (app->controller) {
		const Uint16 lowU16 = (Uint16)(lf * 65535.0f + 0.5f);
		const Uint16 highU16 = (Uint16)(hf * 65535.0f + 0.5f);
		if (SDL_GameControllerRumble(app->controller, lowU16, highU16, (Uint32)durationMs) == 0) {
			rumbled = true;
		}
	}
	if (!rumbled && app->haptic) {
		float strength = (lf > hf) ? lf : hf;
		SDL_HapticRumbleInit(app->haptic);
		SDL_HapticRumblePlay(app->haptic, strength, (Uint32)durationMs);
	}
#endif
}

static void hostFormatKeyboardBinding(int keyCode, char *buf, int bufSize) {
	if (!buf || bufSize <= 0) return;
	std::string out;
	int count = 0;
	for (int sc = 0; sc < gKeyScancodeMapSize; ++sc) {
		if (gKeyScancodeMap[sc] == keyCode) {
			const char *name = SDL_GetScancodeName((SDL_Scancode)sc);
			if (name && name[0]) {
				if (count > 0) out += ", ";
				out += name;
				++count;
				if (count >= 3) break;
			}
		}
	}
	snprintf(buf, bufSize, "%s", out.empty() ? "---" : out.c_str());
}

static void hostFormatGamepadBinding(int keyCode, char *buf, int bufSize) {
	if (!buf || bufSize <= 0) return;
	std::string out;
	int count = 0;
	for (int btn = 0; btn < kGamepadMapSize; ++btn) {
		if (gGamepadMap[btn] == keyCode && nameForGamepadButton(btn)) {
			const char *name = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)btn);
			if (name && name[0]) {
				if (count > 0) out += ", ";
				// Capitalize first letter for cleaner UI display
				std::string pretty = name;
				if (!pretty.empty()) pretty[0] = (char)toupper((unsigned char)pretty[0]);
				out += pretty;
				++count;
				if (count >= 2) break;
			}
		}
	}
	snprintf(buf, bufSize, "%s", out.empty() ? "---" : out.c_str());
}

static void hostRebindKeyboard(int keyCode, int sdlScancode) {
	if (sdlScancode <= 0 || sdlScancode >= gKeyScancodeMapSize) return;
	for (int sc = 0; sc < gKeyScancodeMapSize; ++sc) {
		if (gKeyScancodeMap[sc] == keyCode) {
			gKeyScancodeMap[sc] = 0;
		}
	}
	gKeyScancodeMap[sdlScancode] = keyCode;
	saveControlsCfg();
}

static void hostRebindGamepad(int keyCode, int sdlControllerButton) {
	if (sdlControllerButton < 0 || sdlControllerButton >= kGamepadMapSize) return;
	if (!nameForGamepadButton(sdlControllerButton)) return;
	for (int btn = 0; btn < kGamepadMapSize; ++btn) {
		if (gGamepadMap[btn] == keyCode && nameForGamepadButton(btn)) {
			gGamepadMap[btn] = 0;
		}
	}
	gGamepadMap[sdlControllerButton] = keyCode;
	saveControlsCfg();
}

static void hostResetKeybinds() {
	applyDefaultKeyMap();
	saveControlsCfg();
}

static void hostTestRumble() {
	playControllerRumble(&gApp, 0.75f, 0.55f, 260);
}

static const char *hostGetControllerName() {
	if (gApp.controller) {
		return SDL_GameControllerName(gApp.controller);
	}
	if (gApp.joystick) {
		return SDL_JoystickName(gApp.joystick);
	}
	return nullptr;
}

static const OverlayHostCallbacks kOverlayHostCallbacks = {
	hostFormatKeyboardBinding,
	hostFormatGamepadBinding,
	hostRebindKeyboard,
	hostRebindGamepad,
	hostResetKeybinds,
	hostTestRumble,
	hostGetControllerName
};

static void openControllerAtIndex(AppState *app, int deviceIndex, bool notify) {
	if (!app || app->controller || !SDL_IsGameController(deviceIndex)) return;
	app->controller = SDL_GameControllerOpen(deviceIndex);
	if (app->controller) {
		const char *name = SDL_GameControllerName(app->controller);
		fprintf(stdout, "Using controller '%s'\n", name ? name : "Gamepad");
#ifndef __EMSCRIPTEN__
		if (!app->haptic) {
			app->haptic = SDL_HapticOpenFromJoystick(SDL_GameControllerGetJoystick(app->controller));
			if (app->haptic && !SDL_HapticRumbleSupported(app->haptic)) {
				SDL_HapticClose(app->haptic);
				app->haptic = nullptr;
			}
		}
#endif
		if (notify) {
			char msg[128];
			snprintf(msg, sizeof(msg), "Gamepad Connected: %s", name ? name : "Controller");
			app->overlay.pushToast(msg, kToastSuccess);
		}
	}
}

static SDL_AudioDeviceID gAudioDev = 0;

static void lockAudio(int lock) {
	if (gAudioDev == 0) return;
	if (lock) {
		SDL_LockAudioDevice(gAudioDev);
	} else {
		SDL_UnlockAudioDevice(gAudioDev);
	}
}

static void setupAudio(GameStub *stub) {
	SDL_AudioSpec desired, obtained;
	memset(&desired, 0, sizeof(desired));
	memset(&obtained, 0, sizeof(obtained));
	desired.freq = 22050;
	desired.format = AUDIO_S16SYS;
	desired.channels = 2;
	desired.samples = 1024;
	StubMixProc mix = stub->getMixProc(desired.freq, desired.format, lockAudio);
	if (mix.proc) {
		desired.callback = mix.proc;
		desired.userdata = mix.data;
		gAudioDev = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
		if (gAudioDev != 0) {
			fprintf(stdout, "Audio opened: %d Hz, %d ch, %d samples\n", obtained.freq, obtained.channels, obtained.samples);
			fflush(stdout);
			SDL_PauseAudioDevice(gAudioDev, 0);
		} else {
			fprintf(stderr, "SDL_OpenAudioDevice failed: %s\n", SDL_GetError());
		}
	}
}

static void setAspectRatio(int w, int h) {
	const float currentAspectRatio = w / (float)(h > 0 ? h : 1);
	_aspectRatio[0] = 0.0f;
	_aspectRatio[1] = 0.0f;
	_aspectRatio[2] = 1.0f;
	_aspectRatio[3] = 1.0f;
	if (currentAspectRatio > gAspectRatio) {
		const float inset = 1.0f - gAspectRatio / currentAspectRatio;
		_aspectRatio[0] = inset / 2.0f;
		_aspectRatio[2] = 1.0f - inset;
	} else if (currentAspectRatio < gAspectRatio) {
		const float inset = 1.0f - currentAspectRatio / gAspectRatio;
		_aspectRatio[1] = inset / 2.0f;
		_aspectRatio[3] = 1.0f - inset;
	}
}

static int transformPointerX(int x) {
	return int((x - _aspectRatio[0] * gWindowW) * 320 / (_aspectRatio[2] * gWindowW));
}

static int transformPointerY(int y) {
	return int((y - _aspectRatio[1] * gWindowH) * 200 / (_aspectRatio[3] * gWindowH));
}

static void syncBrowserSaves() {
#ifdef __EMSCRIPTEN__
	EM_ASM({
		if (typeof FS !== 'undefined' && FS.syncfs) {
			FS.syncfs(false, function(err) {
				if (err) console.warn('IDBFS save sync error:', err);
			});
		}
	});
#endif
}

static float applyAxisDeadzone(int raw, float deadzone = 0.18f) {
	float v = raw / 32767.0f;
	if (v > 1.0f) v = 1.0f;
	if (v < -1.0f) v = -1.0f;
	if (v > -deadzone && v < deadzone) return 0.0f;
	const float sign = v >= 0.0f ? 1.0f : -1.0f;
	return sign * ((sign * v - deadzone) / (1.0f - deadzone));
}

#ifndef __EMSCRIPTEN__
static void dumpCompositeOverlayTGA(const char *path, int w, int h) {
	if (w <= 0 || h <= 0) return;
	std::vector<uint8_t> rgba((size_t)w * (size_t)h * 4);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
	FILE *fp = fopen(path, "wb");
	if (!fp) return;
	uint8_t hdr[18];
	memset(hdr, 0, sizeof(hdr));
	hdr[2] = 2; // uncompressed true-color
	hdr[12] = (uint8_t)(w & 0xFF);
	hdr[13] = (uint8_t)((w >> 8) & 0xFF);
	hdr[14] = (uint8_t)(h & 0xFF);
	hdr[15] = (uint8_t)((h >> 8) & 0xFF);
	hdr[16] = 24;
	fwrite(hdr, 1, sizeof(hdr), fp);
	std::vector<uint8_t> row((size_t)w * 3);
	for (int y = 0; y < h; ++y) {
		const uint8_t *src = &rgba[(size_t)y * (size_t)w * 4];
		for (int x = 0; x < w; ++x) {
			row[x * 3 + 0] = src[x * 4 + 2];
			row[x * 3 + 1] = src[x * 4 + 1];
			row[x * 3 + 2] = src[x * 4 + 0];
		}
		fwrite(row.data(), 1, row.size(), fp);
	}
	fclose(fp);
}
#endif

static void toggleFullscreen(AppState *app) {
#ifndef __EMSCRIPTEN__
	if (!app || !app->window) return;
	app->fullscreen = !app->fullscreen;
	SDL_SetWindowFullscreen(app->window, app->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
	app->overlay.pushToast(app->fullscreen ? "Display: Fullscreen" : "Display: Windowed", kToastInfo);
#else
	(void)app;
#endif
}

static void setPointerLock(AppState *app, bool locked) {
	if (app->pointerLocked == locked) return;
	app->pointerLocked = locked;
	SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE);
}

static void syncAudioPause(AppState *app) {
	if (gAudioDev == 0 || !app) return;
	const bool shouldPause = app->paused || app->overlay.isMenuOpen();
	SDL_PauseAudioDevice(gAudioDev, shouldPause ? 1 : 0);
}

static void appFrame(void *userdata) {
	AppState *app = (AppState *)userdata;
	if (!app || !app->running) {
		return;
	}

	// Release pointer lock automatically if we enter Menu/Inventory/Cutscene, Options Menu, or Classic Mode
	if (app->pointerLocked && (app->overlay.isMenuOpen() || !app->stub->wantsPointerLock())) {
		setPointerLock(app, false);
	}

	int w = gWindowW;
	int h = gWindowH;
	SDL_Event ev;
	while (SDL_PollEvent(&ev)) {
		const bool wasCapturing = app->overlay.isCapturingInput();
		app->overlay.processEvent(&ev);

		if (ev.type == SDL_QUIT) {
			app->quitGame = true;
			continue;
		}
		if (ev.type == SDL_CONTROLLERDEVICEADDED) {
			openControllerAtIndex(app, ev.cdevice.which, true);
			continue;
		}
		if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
			if (app->controller && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(app->controller)) == ev.cdevice.which) {
				SDL_GameControllerClose(app->controller);
				app->controller = nullptr;
				if (app->haptic) {
					SDL_HapticClose(app->haptic);
					app->haptic = nullptr;
				}
				app->gpLeftX = app->gpLeftY = app->gpRightX = app->gpRightY = 0.0f;
				app->gpLTriggerDown = app->gpRTriggerDown = false;
				app->overlay.pushToast("Gamepad Disconnected", kToastWarning);
			}
			continue;
		}
		if (ev.type == SDL_WINDOWEVENT) {
			switch (ev.window.event) {
			case SDL_WINDOWEVENT_RESIZED:
			case SDL_WINDOWEVENT_SIZE_CHANGED:
				w = ev.window.data1;
				h = ev.window.data2;
				break;
			case SDL_WINDOWEVENT_FOCUS_GAINED:
			case SDL_WINDOWEVENT_FOCUS_LOST:
				app->paused = (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST);
				if (app->paused) {
					setPointerLock(app, false);
					app->rightMouseDrag = false;
				}
				syncAudioPause(app);
				break;
			}
			continue;
		}
#ifdef __APPLE__
		if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
			ev.key.keysym.sym == SDLK_q && (ev.key.keysym.mod & KMOD_GUI)) {
			app->quitGame = true;
			continue;
		}
		if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
			((ev.key.keysym.sym == SDLK_f && (ev.key.keysym.mod & KMOD_GUI) && (ev.key.keysym.mod & KMOD_CTRL)) ||
			 (ev.key.keysym.sym == SDLK_RETURN && (ev.key.keysym.mod & KMOD_GUI)))) {
			toggleFullscreen(app);
			continue;
		}
#endif
		if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
			(ev.key.keysym.sym == SDLK_F11 || (ev.key.keysym.sym == SDLK_RETURN && (ev.key.keysym.mod & KMOD_ALT)))) {
			toggleFullscreen(app);
			continue;
		}
		if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F10 && !ev.key.repeat && !wasCapturing) {
			app->overlay.toggleMenu();
			if (app->overlay.isMenuOpen()) {
				setPointerLock(app, false);
				app->rightMouseDrag = false;
			}
			continue;
		}
		if (app->overlay.isMenuOpen()) {
			if (!wasCapturing && ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE && !ev.key.repeat) {
				app->overlay.setMenuOpen(false);
			}
			continue;
		}

		switch (ev.type) {
		case SDL_KEYUP:
			if (ev.key.keysym.scancode < gKeyScancodeMapSize && gKeyScancodeMap[ev.key.keysym.scancode] != 0) {
				app->stub->queueKeyInput(gKeyScancodeMap[ev.key.keysym.scancode], 0);
			} else {
				switch (ev.key.keysym.sym) {
				case SDLK_EXCLAIM:
					app->stub->queueKeyInput(kKeyCodeCheatLifeCounter, 1);
					break;
				case SDLK_F5:
					app->stub->saveState(gSaveSlot);
					syncBrowserSaves();
					break;
				case SDLK_F9:
					app->stub->loadState(gSaveSlot);
					break;
				case SDLK_t:
					app->stub->takeScreenshot();
					break;
				case SDLK_PLUS:
				case SDLK_KP_PLUS:
					if (gSaveSlot < 10) {
						++gSaveSlot;
						char slotMsg[48];
						snprintf(slotMsg, sizeof(slotMsg), "Quick Save Slot: %d", gSaveSlot);
						app->overlay.pushToast(slotMsg, kToastInfo);
					}
					break;
				case SDLK_MINUS:
				case SDLK_KP_MINUS:
					if (gSaveSlot > 1) {
						--gSaveSlot;
						char slotMsg[48];
						snprintf(slotMsg, sizeof(slotMsg), "Quick Save Slot: %d", gSaveSlot);
						app->overlay.pushToast(slotMsg, kToastInfo);
					}
					break;
				case SDLK_F1:
					app->stub->queueKeyInput(kKeyCodeToggleFog, 1);
					app->stub->saveRemasterConfig();
					break;
				case SDLK_F2:
					app->stub->queueKeyInput(kKeyCodeToggleGouraudShading, 1);
					app->stub->saveRemasterConfig();
					break;
				case SDLK_F3:
					app->stub->queueKeyInput(kKeyCodeToggleModernControls, 1);
					app->stub->saveRemasterConfig();
					if (!app->stub->wantsPointerLock()) {
						setPointerLock(app, false);
					}
					break;
				case SDLK_LEFTBRACKET:
					app->stub->queueKeyInput(kKeyCodeFovDecrease, 1);
					app->stub->saveRemasterConfig();
					break;
				case SDLK_RIGHTBRACKET:
					app->stub->queueKeyInput(kKeyCodeFovIncrease, 1);
					app->stub->saveRemasterConfig();
					break;
				}
			}
			break;
		case SDL_KEYDOWN:
			if (ev.key.keysym.sym == SDLK_ESCAPE && app->pointerLocked) {
				setPointerLock(app, false);
			}
			if (ev.key.keysym.scancode < gKeyScancodeMapSize && gKeyScancodeMap[ev.key.keysym.scancode] != 0) {
				app->stub->queueKeyInput(gKeyScancodeMap[ev.key.keysym.scancode], 1);
			}
			break;
		case SDL_JOYHATMOTION:
			if (app->joystick) {
				app->stub->queueKeyInput(kKeyCodeUp,    (ev.jhat.value & SDL_HAT_UP)    != 0);
				app->stub->queueKeyInput(kKeyCodeDown,  (ev.jhat.value & SDL_HAT_DOWN)  != 0);
				app->stub->queueKeyInput(kKeyCodeLeft,  (ev.jhat.value & SDL_HAT_LEFT)  != 0);
				app->stub->queueKeyInput(kKeyCodeRight, (ev.jhat.value & SDL_HAT_RIGHT) != 0);
			}
			break;
		case SDL_JOYAXISMOTION:
			if (app->joystick) {
				switch (ev.jaxis.axis) {
				case 0:
					app->stub->queueKeyInput(kKeyCodeLeft,  (ev.jaxis.value < -kJoystickCommitValue));
					app->stub->queueKeyInput(kKeyCodeRight, (ev.jaxis.value >  kJoystickCommitValue));
					break;
				case 1:
					app->stub->queueKeyInput(kKeyCodeUp,   (ev.jaxis.value < -kJoystickCommitValue));
					app->stub->queueKeyInput(kKeyCodeDown, (ev.jaxis.value >  kJoystickCommitValue));
					break;
				}
			}
			break;
		case SDL_JOYBUTTONDOWN:
		case SDL_JOYBUTTONUP:
			if (app->joystick && ev.jbutton.button >= 0 && ev.jbutton.button < kJoystickMapSize) {
				if (gJoystickMap[ev.jbutton.button] != 0) {
					app->stub->queueKeyInput(gJoystickMap[ev.jbutton.button], ev.jbutton.state == SDL_PRESSED);
				}
			}
			break;
		case SDL_CONTROLLERAXISMOTION:
			if (app->controller) {
				switch (ev.caxis.axis) {
				case SDL_CONTROLLER_AXIS_LEFTX:
					app->gpLeftX = applyAxisDeadzone(ev.caxis.value);
					if (!app->stub->isModernControlsEnabled()) {
						app->stub->queueKeyInput(kKeyCodeLeft,  (ev.caxis.value < -kJoystickCommitValue));
						app->stub->queueKeyInput(kKeyCodeRight, (ev.caxis.value >  kJoystickCommitValue));
					}
					break;
				case SDL_CONTROLLER_AXIS_LEFTY:
					app->gpLeftY = -applyAxisDeadzone(ev.caxis.value); // up = +1
					if (!app->stub->isModernControlsEnabled()) {
						app->stub->queueKeyInput(kKeyCodeUp,   (ev.caxis.value < -kJoystickCommitValue));
						app->stub->queueKeyInput(kKeyCodeDown, (ev.caxis.value >  kJoystickCommitValue));
					}
					break;
				case SDL_CONTROLLER_AXIS_RIGHTX:
					app->gpRightX = applyAxisDeadzone(ev.caxis.value);
					break;
				case SDL_CONTROLLER_AXIS_RIGHTY:
					app->gpRightY = applyAxisDeadzone(ev.caxis.value);
					break;
				case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: {
					const bool down = ev.caxis.value > 12000;
					if (down != app->gpRTriggerDown) {
						app->gpRTriggerDown = down;
						app->stub->queueKeyInput(kKeyCodeCtrl, down ? 1 : 0);
					}
					break;
				}
				case SDL_CONTROLLER_AXIS_TRIGGERLEFT: {
					const bool down = ev.caxis.value > 12000;
					if (down != app->gpLTriggerDown) {
						app->gpLTriggerDown = down;
						app->stub->queueKeyInput(kKeyCodeAlt, down ? 1 : 0);
					}
					break;
				}
				}
				app->stub->queueAnalogMove(app->gpLeftX, app->gpLeftY);
			}
			break;
		case SDL_CONTROLLERBUTTONDOWN:
		case SDL_CONTROLLERBUTTONUP:
			if (app->controller && gGamepadMap[ev.cbutton.button] != 0) {
				app->stub->queueKeyInput(gGamepadMap[ev.cbutton.button], ev.cbutton.state == SDL_PRESSED);
			}
			break;
		case SDL_MOUSEMOTION:
			if (app->pointerLocked || app->rightMouseDrag) {
				const float sens = 0.45f * app->mouseSensitivity; // smooth 1024-angle units per pixel
				app->stub->queueLookDelta(ev.motion.xrel * sens, ev.motion.yrel * sens);
			} else {
				if (ev.motion.state & SDL_BUTTON_LMASK) {
					app->stub->queueTouchInput(0, transformPointerX(ev.motion.x), transformPointerY(ev.motion.y), 1);
				}
				if (ev.motion.state & SDL_BUTTON_RMASK) {
					app->stub->queueTouchInput(1, transformPointerX(ev.motion.x), transformPointerY(ev.motion.y), 1);
				}
			}
			break;
		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP: {
			const bool down = (ev.button.state == SDL_PRESSED);
			if (app->stub->wantsPointerLock()) {
				if (ev.button.button == SDL_BUTTON_LEFT) {
					if (down && !app->pointerLocked) {
						setPointerLock(app, true);
					} else if (app->pointerLocked) {
						app->stub->queueKeyInput(kKeyCodeCtrl, down ? 1 : 0);
					}
				} else if (ev.button.button == SDL_BUTTON_RIGHT) {
					if (app->pointerLocked) {
						// Right-click draws/holsters gun smoothly
						app->stub->queueKeyInput(kKeyCodeAlt, down ? 1 : 0);
					} else {
						app->rightMouseDrag = down;
					}
				} else if (ev.button.button == SDL_BUTTON_MIDDLE && down) {
					setPointerLock(app, !app->pointerLocked);
				}
			} else {
				switch (ev.button.button) {
				case SDL_BUTTON_LEFT:
					app->stub->queueTouchInput(0, transformPointerX(ev.button.x), transformPointerY(ev.button.y), down ? 1 : 0);
					break;
				case SDL_BUTTON_RIGHT:
					app->stub->queueTouchInput(1, transformPointerX(ev.button.x), transformPointerY(ev.button.y), down ? 1 : 0);
					break;
				}
			}
			break;
		}
		default:
			break;
		}
	}

	if (app->quitGame) {
#ifdef __EMSCRIPTEN__
		emscripten_cancel_main_loop();
#endif
		return;
	}

	if (w > 0 && h > 0 && (w != gWindowW || h != gWindowH)) {
		gWindowW = w;
		gWindowH = h;
		SDL_GL_GetDrawableSize(app->window, &gDrawableW, &gDrawableH);
		if (gDrawableW <= 0 || gDrawableH <= 0) {
			gDrawableW = gWindowW;
			gDrawableH = gWindowH;
		}
		setAspectRatio(gDrawableW, gDrawableH);
		app->stub->initGL(gDrawableW, gDrawableH, _aspectRatio);
	}

	// Sync sensitivity & rumble preferences from engine settings & update OS cursor visibility
	{
		RemasterSettings curSettings;
		app->stub->getSettings(&curSettings);
		app->mouseSensitivity = curSettings.mouseSensitivity;
		app->stickSensitivity = curSettings.stickSensitivity;
		app->gamepadRumble = curSettings.gamepadRumble;
		app->rumbleStrength = curSettings.rumbleStrength;
	}
	const bool menuOpen = app->overlay.isMenuOpen();
	if (menuOpen != app->prevMenuOpen) {
		app->prevMenuOpen = menuOpen;
		if (menuOpen) {
			setPointerLock(app, false);
			SDL_ShowCursor(SDL_ENABLE);
		} else {
			SDL_ShowCursor(app->stub->hasCursor() ? SDL_ENABLE : SDL_DISABLE);
		}
		syncAudioPause(app);
	}

	const uint64_t nowMs = SDL_GetTicks64();
	double deltaMs = (app->lastFrameMs == 0) ? (double)kTickDuration : (double)(nowMs - app->lastFrameMs);
	app->lastFrameMs = nowMs;
	if (deltaMs > 250.0) {
		deltaMs = 250.0; // clamp after tab backgrounding
	}
	const float dtSec = (float)(deltaMs * 0.001);

	// Continuous display-rate right-stick camera look (60/120/144+ Hz smooth!)
	if (!app->paused && !menuOpen && app->controller && (app->gpRightX != 0.0f || app->gpRightY != 0.0f)) {
		const float turnSpeed1024PerSec = 512.0f * app->stickSensitivity;
		app->stub->queueLookDelta(app->gpRightX * turnSpeed1024PerSec * dtSec, app->gpRightY * turnSpeed1024PerSec * dtSec);
	}

	if (!app->paused) {
		int steps = 0;
		if (!menuOpen) {
			app->tickAccumMs += deltaMs;
			while (app->tickAccumMs >= (double)kTickDuration && steps < 4) {
				app->stub->doTick((unsigned int)nowMs);
				app->tickAccumMs -= (double)kTickDuration;
				++steps;
			}
		}
		const float interpAlpha = menuOpen ? 1.0f : (float)(app->tickAccumMs / (double)kTickDuration);
		static int sFrameNum = 0;
		const bool shouldDraw = menuOpen || app->stub->isHighFpsRenderState() || steps > 0;
		if (shouldDraw) {
			app->stub->drawGL(interpAlpha);
			++sFrameNum;
			if (sFrameNum == 14 && getenv("F2B_DUMP_OPTIONS")) {
				app->overlay.setMenuOpen(true);
			}
			bool reqFullscreen = false;
			app->overlay.render(app->stub, gSaveSlot, dtSec, app->fullscreen, &reqFullscreen, &app->quitGame, &kOverlayHostCallbacks);
			if (reqFullscreen) {
				toggleFullscreen(app);
			}
			if (sFrameNum == 15 && getenv("F2B_DUMP_FRAME")) {
				app->stub->takeScreenshot();
			}
#ifndef __EMSCRIPTEN__
			if (sFrameNum == 16 && getenv("F2B_DUMP_OPTIONS")) {
				dumpCompositeOverlayTGA(getenv("F2B_DUMP_OPTIONS"), gDrawableW, gDrawableH);
			}
#endif
			SDL_GL_SwapWindow(app->window);
		}
		if (app->stub->popNeedsBrowserSync()) {
			syncBrowserSaves();
		}
		{
			const int menuAct = app->stub->popMenuHostAction();
			if (menuAct == 1) {
				app->overlay.setMenuOpen(true);
				setPointerLock(app, false);
				app->rightMouseDrag = false;
			} else if (menuAct == 2) {
#ifdef __EMSCRIPTEN__
				app->overlay.pushToast("Close browser tab to exit", kToastInfo);
#else
				app->quitGame = true;
#endif
			}
		}
		if (steps > 0) {
			float rLow = 0.0f, rHigh = 0.0f;
			int rMs = 0;
			if (app->stub->popRumble(&rLow, &rHigh, &rMs)) {
				playControllerRumble(app, rLow, rHigh, rMs);
			} else if (app->stub->shouldVibrate()) {
				playControllerRumble(app, 0.85f, 0.60f, 340);
			}
		}
	} else {
#ifndef __EMSCRIPTEN__
		SDL_Delay(16);
#endif
	}
}

#ifdef __APPLE__
static bool hasF2BDataDir(const std::filesystem::path &dir) {
	namespace fs = std::filesystem;
	std::error_code ec;
	if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return false;
	for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
	     !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
		if (it.depth() > 3) {
			it.disable_recursion_pending();
			continue;
		}
		if (it->is_regular_file(ec)) {
			std::string fn = it->path().filename().string();
			if (strcasecmp(fn.c_str(), "player.ini") == 0) {
				std::string parent = it->path().parent_path().filename().string();
				if (strcasecmp(parent.c_str(), "data") == 0) {
					return true;
				}
			}
		}
	}
	return false;
}

static std::string promptMacFolderPicker() {
	FILE *pipe = popen("osascript -e 'POSIX path of (choose folder with prompt \"Select your PC DOS Fade to Black folder (containing DATA/PLAYER.INI):\")' 2>/dev/null", "r");
	if (!pipe) return "";
	char buf[1024];
	std::string result;
	if (fgets(buf, sizeof(buf), pipe)) {
		result = buf;
		while (!result.empty() && (result.back() == '\n' || result.back() == '\r' || result.back() == '/')) {
			result.pop_back();
		}
	}
	pclose(pipe);
	return result;
}

static void prepareMacBundleArgs(int argc, char *argv[], std::vector<std::string> &outStorage, std::vector<char *> &outArgv) {
	namespace fs = std::filesystem;
	bool hasData = false, hasSave = false, hasSf2 = false, hasSubtitles = false;
	for (int i = 0; i < argc; ++i) {
		if (i > 0 && strncmp(argv[i], "-psn_", 5) == 0) {
			continue; // Strip macOS Finder Process Serial Number argument
		}
		if (strncmp(argv[i], "--datapath", 10) == 0) hasData = true;
		if (strncmp(argv[i], "--savepath", 10) == 0) hasSave = true;
		if (strncmp(argv[i], "--soundfont", 11) == 0) hasSf2 = true;
		if (strcmp(argv[i], "--subtitles") == 0) hasSubtitles = true;
		outStorage.push_back(argv[i]);
	}

	std::string baseDir;
	if (char *base = SDL_GetBasePath()) {
		baseDir = base;
		SDL_free(base);
	}
	const char *homeEnv = getenv("HOME");
	const std::string home = homeEnv ? homeEnv : "";

	if (!hasSf2 && !baseDir.empty()) {
		std::error_code ec;
		fs::path sf = fs::path(baseDir) / "soundfont.sf2";
		if (fs::is_regular_file(sf, ec)) {
			outStorage.push_back("--soundfont=" + sf.string());
		}
	}
	if (!hasSave && !home.empty()) {
		std::error_code ec;
		fs::path saveDir = fs::path(home) / "Library" / "Application Support" / "FadeToBlackRemaster" / "saves";
		fs::create_directories(saveDir, ec);
		outStorage.push_back("--savepath=" + saveDir.string());
	}
	if (!hasData) {
		std::vector<fs::path> candidates;
		if (!baseDir.empty()) {
			// Inside Foo.app/Contents/Resources/ -> climb up to folder containing Foo.app
			fs::path p(baseDir);
			candidates.push_back(p / "Fade_to_Black");
			candidates.push_back(p.parent_path().parent_path().parent_path() / "Fade_to_Black");
			candidates.push_back(p.parent_path().parent_path().parent_path());
		}
		if (!home.empty()) {
			candidates.push_back(fs::path(home) / "Library" / "Application Support" / "FadeToBlackRemaster" / "data");
			candidates.push_back(fs::path(home) / "Documents" / "Fade_to_Black");
			candidates.push_back(fs::path(home) / "Downloads" / "Fade_to_Black");
		}
		std::string found;
		for (const auto &c : candidates) {
			if (hasF2BDataDir(c)) {
				found = c.string();
				break;
			}
		}
		if (found.empty()) {
			found = promptMacFolderPicker();
		}
		if (!found.empty()) {
			outStorage.push_back("--datapath=" + found);
		}
	}
	if (!hasSubtitles) {
		outStorage.push_back("--subtitles");
	}
	for (auto &s : outStorage) {
		outArgv.push_back(&s[0]);
	}
}
#endif

static int startEngine(int argc, char *argv[]) {
	gApp.stub = GameStub_create();
	if (!gApp.stub) {
		return -1;
	}
#ifdef __APPLE__
	std::vector<std::string> macArgStorage;
	std::vector<char *> macArgv;
	prepareMacBundleArgs(argc, argv, macArgStorage, macArgv);
	int ret = gApp.stub->setArgs((int)macArgv.size(), macArgv.data());
#else
	int ret = gApp.stub->setArgs(argc, argv);
#endif
	if (ret != 0) {
		return ret;
	}

	Uint32 initFlags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER;
#ifndef __EMSCRIPTEN__
	initFlags |= SDL_INIT_HAPTIC;
#endif
	if (SDL_Init(initFlags) != 0) {
		fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return -1;
	}

	// Request OpenGL 3.3 Core on Desktop, OpenGL ES 3.0 (WebGL 2.0) in Browser
#ifdef __EMSCRIPTEN__
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#ifdef __APPLE__
	// Mandatory on macOS to receive an OpenGL 3.3 Core context instead of 2.1 Legacy
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
#endif
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
	// Enable 4x MSAA for razor-sharp faceted vector edges on both Desktop & WebGL 2.0
	SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
	SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);

	SDL_ShowCursor(gApp.stub->hasCursor() ? SDL_ENABLE : SDL_DISABLE);

	const bool widescreen = true;
	const int displayMode = gApp.stub->getDisplayMode();
	gAspectRatio = gApp.stub->getAspectRatio(widescreen);
	gWindowW = kDefaultW;
	gWindowH = (int)(gWindowW / gAspectRatio);

	int flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
#ifdef __APPLE__
	flags |= SDL_WINDOW_ALLOW_HIGHDPI;
#endif
	if (displayMode != kDisplayModeWindow) {
		flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
		gApp.fullscreen = true;
	}

	gApp.window = SDL_CreateWindow(g_caption, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, gWindowW, gWindowH, flags | SDL_WINDOW_SHOWN);
	if (!gApp.window) {
		// Graceful fallback if MSAA is unsupported on a driver
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
		SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
		gApp.window = SDL_CreateWindow(g_caption, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, gWindowW, gWindowH, flags | SDL_WINDOW_SHOWN);
	}
	if (!gApp.window) {
		fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		return -1;
	}
	SDL_ShowWindow(gApp.window);
	SDL_RaiseWindow(gApp.window);

#ifndef __EMSCRIPTEN__
	SDL_Surface *icon = SDL_LoadBMP(kIconBmp);
	if (icon) {
		SDL_SetWindowIcon(gApp.window, icon);
		SDL_FreeSurface(icon);
	}
#endif

	SDL_GetWindowSize(gApp.window, &gWindowW, &gWindowH);
	SDL_GL_GetDrawableSize(gApp.window, &gDrawableW, &gDrawableH);
	if (gDrawableW <= 0 || gDrawableH <= 0) {
		gDrawableW = gWindowW;
		gDrawableH = gWindowH;
	}
	setAspectRatio(gDrawableW, gDrawableH);

	gApp.glcontext = SDL_GL_CreateContext(gApp.window);
	if (!gApp.glcontext) {
		fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
		return -1;
	}
	if (!f2bLoadGLFunctions()) {
		fprintf(stderr, "Failed to load required OpenGL 3.3 Core functions\n");
		return -1;
	}
	fprintf(stdout, "GL_VERSION: %s | GL_RENDERER: %s\n",
		(const char *)glGetString(GL_VERSION),
		(const char *)glGetString(GL_RENDERER));
	fflush(stdout);
#ifndef __EMSCRIPTEN__
	SDL_GL_SetSwapInterval(1);
#endif

	ret = gApp.stub->init();
	if (ret != 0) {
		return ret;
	}

	setupKeyMap();
	setupAudio(gApp.stub);

	if (SDL_NumJoysticks() > 0) {
		SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
		openControllerAtIndex(&gApp, kJoystickDefaultIndex, false);
		if (!gApp.controller) {
			gApp.joystick = SDL_JoystickOpen(kJoystickDefaultIndex);
			if (gApp.joystick) {
				fprintf(stdout, "Using joystick '%s'\n", SDL_JoystickName(gApp.joystick));
#ifndef __EMSCRIPTEN__
				gApp.haptic = SDL_HapticOpenFromJoystick(gApp.joystick);
				if (gApp.haptic && !SDL_HapticRumbleSupported(gApp.haptic)) {
					SDL_HapticClose(gApp.haptic);
					gApp.haptic = nullptr;
				}
#endif
			}
		}
	}

	gApp.stub->initGL(gDrawableW, gDrawableH, _aspectRatio);
	if (!gApp.overlay.init(gApp.window, gApp.glcontext)) {
		fprintf(stderr, "Warning: OverlayUI (ImGui) failed to initialize\n");
	}
	gApp.running = true;
	gApp.lastFrameMs = SDL_GetTicks64();
	gApp.tickAccumMs = kTickDuration; // render first frame immediately
	return 0;
}

static void shutdownEngine() {
	if (gAudioDev != 0) {
		SDL_PauseAudioDevice(gAudioDev, 1);
		SDL_CloseAudioDevice(gAudioDev);
		gAudioDev = 0;
	}
	gApp.overlay.shutdown();
	if (gApp.stub) {
		gApp.stub->quit();
		delete gApp.stub;
		gApp.stub = nullptr;
	}
	if (gApp.glcontext) {
		SDL_GL_DeleteContext(gApp.glcontext);
		gApp.glcontext = nullptr;
	}
	if (gApp.window) {
		SDL_DestroyWindow(gApp.window);
		gApp.window = nullptr;
	}
	if (gApp.controller) {
		SDL_GameControllerClose(gApp.controller);
		gApp.controller = nullptr;
	}
	if (gApp.joystick) {
		SDL_JoystickClose(gApp.joystick);
		gApp.joystick = nullptr;
	}
	if (gApp.haptic) {
		SDL_HapticClose(gApp.haptic);
		gApp.haptic = nullptr;
	}
	SDL_Quit();
	gApp.running = false;
}

#ifdef __EMSCRIPTEN__
extern "C" {

EMSCRIPTEN_KEEPALIVE
int f2b_start_browser(const char *dataPath, const char *savePath, const char *sf2Path) {
	if (gApp.running) {
		return 0;
	}
	std::vector<std::string> argStorage;
	argStorage.push_back("f2b-remaster");
	if (dataPath && dataPath[0]) {
		argStorage.push_back(std::string("--datapath=") + dataPath);
	}
	if (savePath && savePath[0]) {
		argStorage.push_back(std::string("--savepath=") + savePath);
	}
	if (sf2Path && sf2Path[0]) {
		argStorage.push_back(std::string("--soundfont=") + sf2Path);
	}
	argStorage.push_back("--subtitles");
	std::vector<char *> argv;
	for (auto &s : argStorage) {
		argv.push_back(&s[0]);
	}
	const int ret = startEngine((int)argv.size(), argv.data());
	if (ret != 0) {
		fprintf(stderr, "f2b_start_browser failed with code %d\n", ret);
		shutdownEngine();
		return ret;
	}
	emscripten_set_main_loop_arg(appFrame, &gApp, 0, 0);
	return 0;
}

EMSCRIPTEN_KEEPALIVE
void f2b_notify_resize(int w, int h) {
	if (gApp.running && gApp.window && w > 0 && h > 0) {
		SDL_SetWindowSize(gApp.window, w, h);
		gWindowW = w;
		gWindowH = h;
		setAspectRatio(gWindowW, gWindowH);
		gApp.stub->initGL(gDrawableW, gDrawableH, _aspectRatio);
	}
}

EMSCRIPTEN_KEEPALIVE
void f2b_toggle_fog() {
	if (gApp.running && gApp.stub) {
		gApp.stub->queueKeyInput(kKeyCodeToggleFog, 1);
	}
}

EMSCRIPTEN_KEEPALIVE
void f2b_toggle_lighting() {
	if (gApp.running && gApp.stub) {
		gApp.stub->queueKeyInput(kKeyCodeToggleGouraudShading, 1);
	}
}

EMSCRIPTEN_KEEPALIVE
int f2b_toggle_modern_controls() {
	if (gApp.running && gApp.stub) {
		gApp.stub->queueKeyInput(kKeyCodeToggleModernControls, 1);
		gApp.stub->saveRemasterConfig();
		return gApp.stub->isModernControlsEnabled() ? 1 : 0;
	}
	return 1;
}

EMSCRIPTEN_KEEPALIVE
int f2b_is_modern_controls() {
	if (gApp.running && gApp.stub) {
		return gApp.stub->isModernControlsEnabled() ? 1 : 0;
	}
	return 1;
}

EMSCRIPTEN_KEEPALIVE
void f2b_toggle_options() {
	if (gApp.running) {
		gApp.overlay.toggleMenu();
		if (gApp.overlay.isMenuOpen()) {
			setPointerLock(&gApp, false);
			gApp.rightMouseDrag = false;
		}
	}
}

} // extern "C"

int main(int argc, char *argv[]) {
	(void)argc;
	(void)argv;
	// Wait for the web shell (web/index.html) to mount IDBFS and supply game data, then call f2b_start_browser().
	printf("Fade To Black Remaster WebAssembly runtime initialized. Waiting for game assets...\n");
	return 0;
}
#else
int main(int argc, char *argv[]) {
	const int ret = startEngine(argc, argv);
	if (ret != 0) {
		shutdownEngine();
		return ret;
	}
	while (!gApp.quitGame) {
		appFrame(&gApp);
	}
	shutdownEngine();
	return 0;
}
#endif
