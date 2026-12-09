/*
 * Fade To Black engine rewrite
 * Copyright (C) 2006-2012 Gregory Montoir (cyx@users.sourceforge.net)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <deque>
#include <filesystem>
#include <string>
#include "file.h"
#include "game.h"
#include "mixer.h"
#include "sound.h"
#include "render.h"
#include "stub.h"

static const char *USAGE =
	"Fade2Black/OpenGL\n"
	"Usage: f2b [OPTIONS]...\n"
	"  --datapath=PATH             Path to PC data files (default '.')\n"
	"  --language=EN|FR|GR|SP|IT   Language files to use (default 'EN')\n"
	"  --playdemo                  Use inputs from .DEM files\n"
	"  --level=NUM                 Start at level NUM\n"
	"  --voice=EN|FR|GR            Voice files (default 'EN')\n"
	"  --subtitles                 Display cutscene subtitles\n"
	"  --savepath=PATH             Path to save files (default '.')\n"
	"  --fullscreen                Fullscreen display\n"
	"  --fov=DEG                   Field of vision in degrees (75-130)\n"
	"  --soundfont=FILE            SoundFont (.sf2) file for music\n"
	"  --texturefilter=FILTER      Texture filter (default 'linear')\n"
	"  --texturescaler=NAME        Texture scaler (default 'scale2x')\n"
	"  --mouse                     Enable mouse controls\n"
	"  --no-fog                    Disable fog rendering\n"
	"  --no-gouraud                Disable gouraud shading\n"
	"  --psxpath=PATH              Path to PSX data files\n"
;

static const struct {
	FileLanguage lang;
	const char *str;
	bool voice;
} _languages[] = {
	{ kFileLanguage_EN, "EN", true  },
	{ kFileLanguage_FR, "FR", true  },
	{ kFileLanguage_GR, "GR", true  },
	{ kFileLanguage_SP, "SP", false },
	{ kFileLanguage_IT, "IT", false }
};

static FileLanguage parseLanguage(const char *language) {
	if (language) {
		for (int i = 0; i < ARRAYSIZE(_languages); ++i) {
			if (strcasecmp(_languages[i].str, language) == 0) {
				return _languages[i].lang;
			}
		}
	}
	return kFileLanguage_EN;
}

static FileLanguage parseVoice(const char *voice, FileLanguage lang) {
	switch (lang) {
	case kFileLanguage_SP:
	case kFileLanguage_IT:
		if (voice) {
			for (int i = 0; i < ARRAYSIZE(_languages); ++i) {
				if (strcasecmp(_languages[i].str, voice) == 0) {
					if (_languages[i].voice) {
						return _languages[i].lang;
					}
					break;
				}
			}
		}
		// default to English
		return kFileLanguage_EN;
	default:
		// voice must match text for other languages
		return lang;
	}
}

static char *_dataPath;
static char *_savePath;
static char *_psxDataPath;

static const char *kLevelDisplayNames[13] = {
	"1 - Prison",
	"2a - Morph Base A",
	"2b - Morph Base B",
	"2c - Morph Base C",
	"3 - Ancient Ruins",
	"4a - Pyramid A",
	"4b - Pyramid B",
	"4c - Pyramid C",
	"5a - Master Base A",
	"5b - Master Base B",
	"5c - Master Base C",
	"6a - Morph Ship A",
	"6b - Morph Ship B",
};

static const int kAutoSaveSlot = -99;

struct ToastEntry {
	std::string text;
	int kind;
};

struct GameStub_F2B : GameStub {

	enum {
		kStateCutscene,
		kStateGame,
		kStateInventory,
		kStateCabinet,
		kStateMenu,
		kStateInstaller,
	};

	Render *_render;
	Game *_g;
	GameParams _params;
	FileLanguage  _fileLanguage, _fileVoice;
	int _displayMode;
	int _fov;
	int _state, _nextState;
	int _slotState;
	bool _loadState, _saveState;
	int _screenshot;
	bool _takeScreenshot;
	char *_soundFont;
	RenderParams _renderParams;
	char *_textureFilter;
	char *_textureScaler;

	// Remaster QoL & Settings state
	float _mouseSensitivity;
	float _stickSensitivity;
	bool _gamepadRumble;
	int _rumbleStrength;
	bool _autoSaveOnLevel;
	bool _pendingAutoSave;
	int _pendingWarpLevel;
	bool _pendingRestartToast;
	int _pendingMenuHostAction;
	bool _needsBrowserSync;
	std::deque<ToastEntry> _toastQueue;

	GameStub_F2B()
		: _render(0), _g(0),
		_fileLanguage(kFileLanguage_EN), _fileVoice(kFileLanguage_EN), _displayMode(kDisplayModeWindow) {
		_params = GameParams();
		_params.cheats = kCheatAutoReloadGun | kCheatActivateButtonToShoot | kCheatStepWithUpDownInShooting;
		_soundFont = 0;
		memset(&_renderParams, 0, sizeof(_renderParams));
		_renderParams.fog = true;
		_renderParams.gouraud = true;
		_textureFilter = 0;
		_textureScaler = 0;
		_fov = 0;
		_mouseSensitivity = 1.0f;
		_stickSensitivity = 1.0f;
		_gamepadRumble = true;
		_rumbleStrength = 80;
		_autoSaveOnLevel = true;
		_pendingAutoSave = false;
		_pendingWarpLevel = -1;
		_pendingRestartToast = false;
		_pendingMenuHostAction = 0;
		_needsBrowserSync = false;
	}

	void pushToast(const char *msg, int kind = kToastInfo) {
		if (!msg || !msg[0]) return;
		if (_toastQueue.size() >= 16) {
			_toastQueue.pop_front();
		}
		ToastEntry e;
		e.text = msg;
		e.kind = kind;
		_toastQueue.push_back(e);
	}

	void setState(int state) {
		// release
		switch (_state) {
		case kStateCutscene:
			_render->resizeOverlay(0, 0);
			// redraw screen after cutscene played at the end of a level
			if (_g->_changeLevel && _g->_displayPsxLevelLoadingScreen) {
				_g->_displayPsxLevelLoadingScreen = 1;
				_g->displayPsxLevelLoadingScreen();
			}
			break;
		case kStateInventory:
			_g->closeInventory();
			break;
		case kStateCabinet:
			_g->finiCabinet();
			break;
		case kStateMenu:
			_g->finiMenu();
			break;
		case kStateInstaller:
			_g->finiInstaller();
			break;
		}
		// init
		switch (state) {
		case kStateCutscene:
			if (_g->_changeLevel || _g->_endGame) {
				_g->_snd._mix.stopXmi();
			} else {
				_g->_snd._mix.silenceMusicNotes();
			}
			if (!_g->_cut.load(_g->_cut._numToPlay)) {
				_g->_cut.changeToNext();
				if (_g->_cut._numToPlay < 0) {
					state = kStateGame;
					_g->_sceneReady = false;
					_g->_camCut = true;
					_g->updatePalette();
				}
			}
			break;
		case kStateGame:
			_g->_sceneReady = false;
			_g->_camCut = true;
			_g->updatePalette();
			break;
		case kStateInventory:
			if (!_g->initInventory()) {
				return;
			}
			break;
		case kStateCabinet:
			_g->initCabinet();
			break;
		case kStateMenu:
			_g->initMenu();
			break;
		case kStateInstaller:
			_g->initInstaller();
			break;
		}
		_state = state;
	}

	virtual int setArgs(int argc, char *argv[]) {
		char *language = 0;
		char *voice = 0;
		_nextState = kStateCutscene;
		g_utilDebugMask = kDebug_INFO;

		auto parseArg = [&](int &i, const char *name, const char *&outVal) -> bool {
			const size_t len = strlen(name);
			const char *arg = argv[i];
			if (strncmp(arg, name, len) != 0) return false;
			if (arg[len] == '=') {
				outVal = arg + len + 1;
				return true;
			}
			if (arg[len] == '\0' && i + 1 < argc) {
				outVal = argv[++i];
				return true;
			}
			return false;
		};

		for (int i = 1; i < argc; ++i) {
			const char *arg = argv[i];
			const char *val = nullptr;
			if (parseArg(i, "--datapath", val)) {
				_dataPath = strdup(val);
			} else if (parseArg(i, "--language", val)) {
				language = strdup(val);
			} else if (strcmp(arg, "--playdemo") == 0) {
				_params.playDemo = true;
			} else if (parseArg(i, "--level", val)) {
				_params.levelNum = atoi(val);
			} else if (parseArg(i, "--voice", val)) {
				voice = strdup(val);
			} else if (strcmp(arg, "--subtitles") == 0) {
				_params.subtitles = true;
			} else if (parseArg(i, "--savepath", val)) {
				_savePath = strdup(val);
			} else if (parseArg(i, "--debug", val)) {
				g_utilDebugMask |= atoi(val);
			} else if (strcmp(arg, "--fullscreen") == 0) {
				_displayMode = kDisplayModeFullscreen;
			} else if (parseArg(i, "--fov", val)) {
				_fov = atoi(val);
			} else if (parseArg(i, "--alt-level", val)) {
				static const char *levels[] = {
					"1", "2a", "2b", "2c", "3", "4a", "4b", "4c", "5a", "5b", "5c", "6a", "6b", 0
				};
				for (int j = 0; levels[j]; ++j) {
					if (strcasecmp(levels[j], val) == 0) {
						_params.levelNum = j;
						break;
					}
				}
			} else if (parseArg(i, "--soundfont", val)) {
				_soundFont = strdup(val);
				_params.sf2 = _soundFont;
			} else if (parseArg(i, "--texturefilter", val)) {
				_textureFilter = strdup(val);
				_renderParams.textureFilter = _textureFilter;
			} else if (parseArg(i, "--texturescaler", val)) {
				_textureScaler = strdup(val);
				_renderParams.textureScaler = _textureScaler;
			} else if (strcmp(arg, "--mouse") == 0) {
				_params.mouseMode = true;
			} else if (strcmp(arg, "--touch") == 0) {
				_params.touchMode = true;
			} else if (strcmp(arg, "--no-fog") == 0) {
				_renderParams.fog = false;
			} else if (strcmp(arg, "--no-gouraud") == 0) {
				_renderParams.gouraud = false;
			} else if (parseArg(i, "--psxpath", val)) {
				_psxDataPath = strdup(val);
			} else if (parseArg(i, "--cheats", val)) {
				_params.cheats = atoi(val);
			} else if (parseArg(i, "--init-state", val)) {
				static struct {
					const char *name;
					int state;
				} states[] = {
					{ "game", kStateGame },
					{ "installer", kStateInstaller },
					{ "menu", kStateMenu },
					{ 0, -1 },
				};
				for (int j = 0; states[j].name; ++j) {
					if (strcasecmp(states[j].name, val) == 0) {
						_nextState = states[j].state;
						break;
					}
				}
			} else if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
				printf("%s\n", USAGE);
				return -1;
			} else {
				fprintf(stderr, "Unknown option: %s\n%s\n", arg, USAGE);
				return -1;
			}
		}
		_fileLanguage = parseLanguage(language);
		_fileVoice = parseVoice(voice, _fileLanguage);
		free(language);
		language = 0;
		free(voice);
		voice = 0;
		return 0;
	}
	virtual int getDisplayMode() {
		return _displayMode;
	}
	virtual float getAspectRatio(bool widescreen) {
		return widescreen ? (16.0f / 9.0f) : (4.0f / 3.0f);
	}
	virtual bool hasCursor() {
		return _params.mouseMode || _params.touchMode;
	}
	virtual int init() {
		if (!fileInit(_fileLanguage, _fileVoice, _dataPath ? _dataPath : ".", _savePath ? _savePath : ".")) {
			warning("Unable to find PC datafiles");
			return -2;
		}
		if (_psxDataPath) {
			if (!fileInitPsx(_psxDataPath)) {
				warning("Unable to find PlayStation datafiles");
				// PSX data is optional
			}
		}
		_render = new Render(&_renderParams);
		_g = new Game(_render, &_params);
		_g->init();
		loadRemasterConfig();
		_g->_cut._numToPlay = 47;
		_state = -1;
		setState(_nextState);
		_nextState = _state;
		_slotState = 0;
		_loadState = _saveState = false;
		_screenshot = 0;
		_takeScreenshot = false;
		pushToast("Press F10 for Options  |  F3 Modern / Classic", kToastInfo);
		return 0;
	}
	virtual void quit() {
		delete _g;
		_g = 0;
		delete _render;
		_render = 0;
		free(_dataPath);
		_dataPath = 0;
		free(_savePath);
		_savePath = 0;
		free(_psxDataPath);
		_psxDataPath = 0;
		free(_soundFont);
		_soundFont = 0;
		free(_textureFilter);
		_textureFilter = 0;
		free(_textureScaler);
		_textureScaler = 0;
	}
	virtual StubMixProc getMixProc(int rate, int fmt, void (*lock)(int)) {
		StubMixProc mix;
		mix.proc = Mixer::mixCb;
		mix.data = &_g->_snd._mix;
		_g->_snd._mix.setFormat(rate, fmt);
		_g->_snd._mix._lock = lock;
		return mix;
	}
	virtual void queueKeyInput(int keycode, int pressed) {
		switch (keycode) {
		case kKeyCodeLeft:
			if (pressed) _g->inp.dirMask |= kInputDirLeft;
			else _g->inp.dirMask &= ~kInputDirLeft;
			break;
		case kKeyCodeRight:
			if (pressed) _g->inp.dirMask |= kInputDirRight;
			else _g->inp.dirMask &= ~kInputDirRight;
			break;
		case kKeyCodeUp:
			if (pressed) _g->inp.dirMask |= kInputDirUp;
			else _g->inp.dirMask &= ~kInputDirUp;
			break;
		case kKeyCodeDown:
			if (pressed) _g->inp.dirMask |= kInputDirDown;
			else _g->inp.dirMask &= ~kInputDirDown;
			break;
		case kKeyCodeAlt:
			_g->inp.altKey = pressed;
			break;
		case kKeyCodeShift:
			_g->inp.shiftKey = pressed;
			break;
		case kKeyCodeCtrl:
			_g->inp.ctrlKey = pressed;
			break;
		case kKeyCodeSpace:
			_g->inp.spaceKey = pressed;
			break;
		case kKeyCodeTab:
			_g->inp.tabKey = pressed;
			break;
		case kKeyCodeEscape:
			_g->inp.escapeKey = pressed;
			break;
		case kKeyCodeI:
			_g->inp.inventoryKey = pressed;
			break;
		case kKeyCodeJ:
			_g->inp.jumpKey = pressed;
			break;
		case kKeyCodeU:
			_g->inp.useKey = pressed;
			break;
		case kKeyCodeReturn:
			_g->inp.enterKey = pressed;
			break;
		case kKeyCode1:
		case kKeyCode2:
		case kKeyCode3:
		case kKeyCode4:
		case kKeyCode5:
			_g->inp.numKeys[1 + keycode - kKeyCode1] = pressed;
			break;
		case kKeyCodePageUp:
			_g->inp.footStepKey = pressed;
			break;
		case kKeyCodePageDown:
			_g->inp.backStepKey = pressed;
			break;
		case kKeyCodeFarNear:
			_g->inp.farNear = pressed;
			break;
		case kKeyCodeCheatLifeCounter:
			_g->_params.cheats ^= kCheatLifeCounter;
			break;
		case kKeyCodeToggleFog:
			if (pressed) {
				_render->toggleFog();
				pushToast(_render->_fog ? "Atmospheric Fog: ON" : "Atmospheric Fog: OFF", kToastInfo);
			}
			break;
		case kKeyCodeToggleGouraudShading:
			if (pressed) {
				_render->toggleGouraudShading();
				static const char *kShadeNames[3] = {
					"Shading: Flat Unlit",
					"Shading: Crisp Faceted Vector",
					"Shading: Smooth Gouraud"
				};
				pushToast(kShadeNames[CLIP(_render->_shadingMode, 0, 2)], kToastInfo);
			}
			break;
		case kKeyCodeToggleModernControls:
			if (pressed) {
				_g->toggleModernControls();
				pushToast(_g->_modernControls ? "Controls: Modern (WASD + Mouse)" : "Controls: Classic Tank", kToastInfo);
			}
			break;
		case kKeyCodeFovDecrease:
			if (pressed) {
				_render->adjustFov(-5);
				char msg[64];
				snprintf(msg, sizeof(msg), "Field of View: %d deg", _render->getFovDeg());
				pushToast(msg, kToastInfo);
			}
			break;
		case kKeyCodeFovIncrease:
			if (pressed) {
				_render->adjustFov(+5);
				char msg[64];
				snprintf(msg, sizeof(msg), "Field of View: %d deg", _render->getFovDeg());
				pushToast(msg, kToastInfo);
			}
			break;
		}
	}
	void queueTouchInput(int pointer, int x, int y, int down) {
		if (pointer >= 0 && pointer < kPlayerInputPointersCount) {
			_g->inp.pointers[pointer][1] = _g->inp.pointers[pointer][0];
			_g->inp.pointers[pointer][0].x = x;
			_g->inp.pointers[pointer][0].y = y;
			_g->inp.pointers[pointer][0].down = down != 0;
		}
	}
	virtual void queueAnalogMove(float moveX, float moveY) {
		if (_g) {
			_g->inp.analogMoveX = moveX;
			_g->inp.analogMoveY = moveY;
		}
	}
	virtual void queueLookDelta(float deltaX, float deltaY) {
		if (_g && _state == kStateGame) {
			_g->applyLookDelta(deltaX, deltaY);
		}
	}
	virtual bool wantsPointerLock() {
		return _g && _state == kStateGame && _g->_modernControls && !_params.mouseMode && !_params.touchMode;
	}
	virtual bool isHighFpsRenderState() {
		return _g && _state == kStateGame && _g->_sceneReady;
	}
	virtual bool isModernControlsEnabled() {
		return _g && _g->_modernControls;
	}
	virtual void doTick(unsigned int ticks) {
		if (_pendingWarpLevel >= 0 && _pendingWarpLevel < 13) {
			const int targetLevel = _pendingWarpLevel;
			const bool wasRestart = _pendingRestartToast;
			_pendingWarpLevel = -1;
			_pendingRestartToast = false;
			_g->_cut.unload();
			_g->_cut._numToPlay = -1;
			_g->_changeLevel = false;
			_g->_endGame = false;
			_g->_level = targetLevel;
			_g->initLevel(false);
			setState(kStateGame);
			_nextState = kStateGame;
			char msg[96];
			snprintf(msg, sizeof(msg), wasRestart ? "Restarted Level %s" : "Warped to Level %s", kLevelDisplayNames[targetLevel]);
			pushToast(msg, kToastSuccess);
		}
		if (_nextState != _state) {
			setState(_nextState);
		}
		_nextState = _state;
		switch (_state) {
		case kStateCutscene:
			if (!_g->updateCutscene(ticks)) {
				const int cutsceneNum = _g->_cut.changeToNext();
				if (_g->_cut._numToPlay < 0) {
					_nextState = kStateGame;
					if (_g->_level == kLevelGameOver || (g_isDemo && cutsceneNum == 43)) {
						// restart
						_g->_changeLevel = false;
						_g->_level = 0;
						_g->initLevel();
					}
				}
			}
			break;
		case kStateGame:
			if (_g->_changeLevel) {
				_g->_changeLevel = false;
				_g->initLevel(true);
				if (_autoSaveOnLevel && _g->_level >= 0 && _g->_level < 13) {
					_pendingAutoSave = true;
				}
			} else if (_g->_endGame) {
				_g->_endGame = false;
				_g->initLevel();
			}
			if (_g->_displayPsxLevelLoadingScreen) {
				if (_g->displayPsxLevelLoadingScreen()) {
					break;
				}
			}
			_g->updateGameInput();
			_g->doTick();
			if (_pendingAutoSave && _g->_sceneReady) {
				_pendingAutoSave = false;
				if (_g->saveGameState(kAutoSaveSlot)) {
					_needsBrowserSync = true;
					char msg[96];
					const char *lvl = (_g->_level >= 0 && _g->_level < 13) ? kLevelDisplayNames[_g->_level] : "?";
					snprintf(msg, sizeof(msg), "Auto-Save Checkpoint: Level %s", lvl);
					pushToast(msg, kToastSuccess);
					debug(kDebug_INFO, "%s", msg);
				}
			}
			if (_g->inp.inventoryKey) {
				_g->inp.inventoryKey = false;
				_nextState = kStateInventory;
			} else if (_g->inp.escapeKey) {
				_g->inp.escapeKey = false;
				_nextState = kStateMenu;
			} else if (_g->_cut._numToPlay >= 0 && _g->_cut._numToPlayCounter == 0) {
				_nextState = kStateCutscene;
			} else if (_g->_cabinetItemCount != 0) {
				_nextState = kStateCabinet;
			}
			break;
		case kStateInventory:
			_g->updateInventoryInput();
			_g->doInventory();
			if (_g->inp.inventoryKey || _g->inp.escapeKey) {
				_g->inp.inventoryKey = false;
				_g->inp.escapeKey = false;
				_nextState = kStateGame;
			}
			break;
		case kStateCabinet:
			_g->doCabinet();
			if (_g->_cabinetItemCount == 0) {
				_nextState = kStateGame;
			}
			break;
		case kStateMenu:
			if (!_g->doMenu()) {
				const int req = _g->_menuRequestAction;
				_g->_menuRequestAction = kMenuActionNone;
				if (req == kMenuActionOpenOptions) {
					_pendingMenuHostAction = 1;
				} else if (req == kMenuActionRestartLevel) {
					if (_g->_level >= 0 && _g->_level < 13) {
						_pendingWarpLevel = _g->_level;
						_pendingRestartToast = true;
					}
				} else if (req == kMenuActionQuit) {
					_pendingMenuHostAction = 2;
				} else {
					_needsBrowserSync = true;
				}
				_nextState = kStateGame;
			}
			if (_g->_menuDifficultyChanged) {
				_g->_menuDifficultyChanged = false;
				saveRemasterConfig();
				static const char *kDiffNames[3] = { "Difficulty: Easy", "Difficulty: Normal", "Difficulty: Hard" };
				pushToast(kDiffNames[CLIP(_g->_skillLevel, 0, 2)], kToastInfo);
			}
			if (_g->inp.escapeKey) {
				_g->inp.escapeKey = false;
				_nextState = kStateGame;
			}
			break;
		case kStateInstaller:
			_g->doInstaller();
			// _nextState = kStateGame
			break;
		}
		for (int pointer = 0; pointer < kPlayerInputPointersCount; ++pointer) {
			_g->inp.pointers[pointer][1].down = false;
		}
	}
	virtual void initGL(int w, int h, float *ar) {
		_render->resizeScreen(w, h, ar, _fov);
	}
	virtual void drawGL(float interpAlpha) {
		if (_state == kStateGame && _g->_sceneReady) {
			_g->renderFrame(interpAlpha);
		}
		_render->drawOverlay();
		if (_loadState) {
			if (_state != kStateGame) {
				_g->_cut.unload();
				_g->_cut._numToPlay = -1;
				setState(kStateGame);
				_nextState = kStateGame;
			}
			if (_g->loadGameState(_slotState)) {
				_g->_sceneReady = false;
				_g->_camCut = true;
				_g->setGameStateLoad(_slotState);
				char msg[96];
				if (_slotState == kAutoSaveSlot) {
					const char *lvl = (_g->_level >= 0 && _g->_level < 13) ? kLevelDisplayNames[_g->_level] : "?";
					snprintf(msg, sizeof(msg), "Loaded Auto-Save (Level %s)", lvl);
				} else {
					snprintf(msg, sizeof(msg), "Loaded Quick Save (Slot %d)", _slotState);
				}
				pushToast(msg, kToastSuccess);
				debug(kDebug_INFO, "%s", msg);
			} else {
				char msg[96];
				if (_slotState == kAutoSaveSlot) {
					snprintf(msg, sizeof(msg), "No Auto-Save Checkpoint Found");
				} else {
					snprintf(msg, sizeof(msg), "No Quick Save in Slot %d", _slotState);
				}
				pushToast(msg, kToastWarning);
			}
			_loadState = false;
		}
		if (_saveState) {
			if (_state == kStateGame) {
				if (_g->saveGameState(_slotState)) {
					_g->saveScreenshot(true, _slotState);
					_g->setGameStateSave(_slotState);
					_needsBrowserSync = true;
					char msg[96];
					snprintf(msg, sizeof(msg), "Quick Saved (Slot %d)", _slotState);
					pushToast(msg, kToastSuccess);
					debug(kDebug_INFO, "Saved game state to slot %d", _slotState);
				} else {
					pushToast("Failed to Save Game State", kToastWarning);
				}
			} else {
				pushToast("Quick Save Available During Gameplay", kToastWarning);
			}
			_saveState = false;
		}
		if (_takeScreenshot) {
			_g->saveScreenshot(false, _screenshot);
			_takeScreenshot = false;
			char msg[64];
			snprintf(msg, sizeof(msg), "Screenshot #%d Saved", _screenshot);
			pushToast(msg, kToastInfo);
			debug(kDebug_INFO, "Saved screenshot %d", _screenshot);
		}
	}
	virtual void saveState(int slot) {
		_slotState = slot;
		_saveState = true;
	}
	virtual void loadState(int slot) {
		_slotState = slot;
		_loadState = true;
	}
	virtual void takeScreenshot() {
		++_screenshot;
		_takeScreenshot = true;
	}
	virtual bool shouldVibrate() {
		return _g->_conradHit == 2;
	}
	virtual bool popRumble(float *lowFreq, float *highFreq, int *durationMs) {
		if (!_g || _g->_rumbleMs <= 0) {
			return false;
		}
		if (lowFreq) *lowFreq = _g->_rumbleLow;
		if (highFreq) *highFreq = _g->_rumbleHigh;
		if (durationMs) *durationMs = _g->_rumbleMs;
		_g->_rumbleLow = 0.0f;
		_g->_rumbleHigh = 0.0f;
		_g->_rumbleMs = 0;
		return true;
	}
	virtual const char *getSavePath() {
		return (g_fileSavePath && g_fileSavePath[0]) ? g_fileSavePath : ".";
	}
	virtual void getSettings(RemasterSettings *out) {
		if (!out || !_render || !_g) return;
		out->shadingMode = _render->_shadingMode;
		out->videoFilter = _render->_videoFilter;
		out->linearTextures = _render->_linearTextures;
		out->fog = _render->_fog;
		out->dynamicLights = _g->_dynamicLightsEnabled;
		out->fovDeg = _render->getFovDeg();
		out->crosshair = _g->_crosshairEnabled;
		out->modernControls = _g->_modernControls;
		out->mouseSensitivity = _mouseSensitivity;
		out->stickSensitivity = _stickSensitivity;
		out->cameraDistScale = _g->_modernCamDistScale;
		out->autoReload = (_g->_params.cheats & kCheatAutoReloadGun) != 0;
		out->autoDrawOnFire = _g->_autoDrawOnFire;
		out->easyShoot = (_g->_params.cheats & kCheatActivateButtonToShoot) != 0;
		out->stepInShooting = (_g->_params.cheats & kCheatStepWithUpDownInShooting) != 0;
		out->gamepadRumble = _gamepadRumble;
		out->rumbleStrength = _rumbleStrength;
		out->musicVolume = (_g->_snd._mix._musicVolume * 100 + kDefaultVolume / 2) / kDefaultVolume;
		out->sfxVolume = (_g->_snd._mix._soundVolume * 100 + kDefaultVolume / 2) / kDefaultVolume;
		out->voiceVolume = (_g->_snd._mix._voiceVolume * 100 + kDefaultVolume / 2) / kDefaultVolume;
		out->subtitles = _g->_params.subtitles;
		out->autoSaveOnLevel = _autoSaveOnLevel;
		out->skillLevel = CLIP(_g->_skillLevel, 0, 2);
		out->currentLevel = _g->_level;
		out->fps = _render->_framesPerSec;
		out->inGameplay = (_state == kStateGame);
		out->moddedTextureCount = _render->getModdedTextureCount();
	}
	virtual void applySettings(const RemasterSettings *in) {
		if (!in || !_render || !_g) return;
		_render->setShadingMode(in->shadingMode);
		_render->setVideoFilter(in->videoFilter);
		_render->setLinearTextures(in->linearTextures);
		_render->setFog(in->fog);
		_g->_dynamicLightsEnabled = in->dynamicLights;
		_render->setFovDeg(in->fovDeg);
		_g->_crosshairEnabled = in->crosshair;
		if (_g->_modernControls != in->modernControls) {
			_g->toggleModernControls();
		}
		_mouseSensitivity = CLIP(in->mouseSensitivity, 0.15f, 3.0f);
		_stickSensitivity = CLIP(in->stickSensitivity, 0.15f, 3.0f);
		_g->_modernCamDistScale = CLIP(in->cameraDistScale, 0.75f, 1.40f);
		if (in->autoReload) _g->_params.cheats |= kCheatAutoReloadGun;
		else _g->_params.cheats &= ~kCheatAutoReloadGun;
		_g->_autoDrawOnFire = in->autoDrawOnFire;
		if (in->easyShoot) _g->_params.cheats |= kCheatActivateButtonToShoot;
		else _g->_params.cheats &= ~kCheatActivateButtonToShoot;
		if (in->stepInShooting) _g->_params.cheats |= kCheatStepWithUpDownInShooting;
		else _g->_params.cheats &= ~kCheatStepWithUpDownInShooting;
		_gamepadRumble = in->gamepadRumble;
		_rumbleStrength = CLIP(in->rumbleStrength, 0, 100);
		const int mVol = CLIP(in->musicVolume, 0, 100) * kDefaultVolume / 100;
		const int sVol = CLIP(in->sfxVolume, 0, 100) * kDefaultVolume / 100;
		const int vVol = CLIP(in->voiceVolume, 0, 100) * kDefaultVolume / 100;
		_g->_snd._mix.setMusicVolume(mVol);
		_g->_snd._mix.setSoundVolume(sVol);
		_g->_snd._mix.setVoiceVolume(vVol);
		_g->_params.subtitles = in->subtitles;
		_autoSaveOnLevel = in->autoSaveOnLevel;
		_g->_skillLevel = CLIP(in->skillLevel, 0, 2);
	}
	virtual void warpToLevel(int levelNum) {
		if (levelNum >= 0 && levelNum < 13) {
			_pendingWarpLevel = levelNum;
		}
	}
	virtual bool hasAutoSave() {
		return _g && _g->hasSavedGameState(kAutoSaveSlot);
	}
	virtual void loadAutoSave() {
		loadState(kAutoSaveSlot);
	}
	virtual bool hasQuickSave(int slot) {
		return _g && _g->hasSavedGameState(slot);
	}
	virtual bool popToast(char *buf, int bufSize, int *outKind) {
		if (_toastQueue.empty() || !buf || bufSize <= 0) {
			return false;
		}
		const ToastEntry &e = _toastQueue.front();
		snprintf(buf, bufSize, "%s", e.text.c_str());
		if (outKind) *outKind = e.kind;
		_toastQueue.pop_front();
		return true;
	}
	virtual bool popNeedsBrowserSync() {
		const bool v = _needsBrowserSync;
		_needsBrowserSync = false;
		return v;
	}
	virtual int popMenuHostAction() {
		const int act = _pendingMenuHostAction;
		_pendingMenuHostAction = 0;
		return act;
	}
	virtual void loadRemasterConfig() {
		if (!_render || !_g || !g_fileSavePath || !g_fileSavePath[0]) return;
		const std::string cfgPath = std::string(g_fileSavePath) + "/remaster.cfg";
		FILE *fp = fopen(cfgPath.c_str(), "rb");
		if (!fp) return;
		fseek(fp, 0, SEEK_END);
		const long sz = ftell(fp);
		fseek(fp, 0, SEEK_SET);
		if (sz <= 0 || sz > 16384) {
			fclose(fp);
			return;
		}
		std::string text((size_t)sz, '\0');
		const size_t readBytes = fread(&text[0], 1, (size_t)sz, fp);
		fclose(fp);
		text.resize(readBytes);

		RemasterSettings s;
		getSettings(&s);
		size_t pos = 0;
		while (pos < text.size()) {
			size_t nl = text.find('\n', pos);
			if (nl == std::string::npos) nl = text.size();
			std::string line = text.substr(pos, nl - pos);
			pos = nl + 1;
			while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
			size_t eq = line.find('=');
			if (eq == std::string::npos) continue;
			std::string k = line.substr(0, eq);
			std::string v = line.substr(eq + 1);
			if (k == "shadingMode") s.shadingMode = atoi(v.c_str());
			else if (k == "videoFilter") s.videoFilter = atoi(v.c_str());
			else if (k == "linearTextures") s.linearTextures = atoi(v.c_str()) != 0;
			else if (k == "fog") s.fog = atoi(v.c_str()) != 0;
			else if (k == "dynamicLights") s.dynamicLights = atoi(v.c_str()) != 0;
			else if (k == "fovDeg") s.fovDeg = atoi(v.c_str());
			else if (k == "crosshair") s.crosshair = atoi(v.c_str()) != 0;
			else if (k == "modernControls") s.modernControls = atoi(v.c_str()) != 0;
			else if (k == "mouseSensitivity") s.mouseSensitivity = (float)atof(v.c_str());
			else if (k == "stickSensitivity") s.stickSensitivity = (float)atof(v.c_str());
			else if (k == "cameraDistScale") s.cameraDistScale = (float)atof(v.c_str());
			else if (k == "autoReload") s.autoReload = atoi(v.c_str()) != 0;
			else if (k == "autoDrawOnFire") s.autoDrawOnFire = atoi(v.c_str()) != 0;
			else if (k == "easyShoot") s.easyShoot = atoi(v.c_str()) != 0;
			else if (k == "stepInShooting") s.stepInShooting = atoi(v.c_str()) != 0;
			else if (k == "gamepadRumble") s.gamepadRumble = atoi(v.c_str()) != 0;
			else if (k == "rumbleStrength") s.rumbleStrength = atoi(v.c_str());
			else if (k == "musicVolume") s.musicVolume = atoi(v.c_str());
			else if (k == "sfxVolume") s.sfxVolume = atoi(v.c_str());
			else if (k == "voiceVolume") s.voiceVolume = atoi(v.c_str());
			else if (k == "subtitles") s.subtitles = atoi(v.c_str()) != 0;
			else if (k == "autoSaveOnLevel") s.autoSaveOnLevel = atoi(v.c_str()) != 0;
			else if (k == "skillLevel") s.skillLevel = atoi(v.c_str());
		}
		applySettings(&s);
		if (_fov > 0) {
			_render->setFovDeg(_fov);
		}
		debug(kDebug_INFO, "Loaded settings from '%s'", cfgPath.c_str());
	}
	virtual void saveRemasterConfig() {
		if (!_render || !_g || !g_fileSavePath || !g_fileSavePath[0]) return;
		std::error_code ec;
		std::filesystem::create_directories(g_fileSavePath, ec);
		const std::string cfgPath = std::string(g_fileSavePath) + "/remaster.cfg";
		FILE *fp = fopen(cfgPath.c_str(), "wb");
		if (!fp) return;
		RemasterSettings s;
		getSettings(&s);
		char buf[1024];
		int len = snprintf(buf, sizeof(buf),
			"shadingMode=%d\n"
			"videoFilter=%d\n"
			"linearTextures=%d\n"
			"fog=%d\n"
			"dynamicLights=%d\n"
			"fovDeg=%d\n"
			"crosshair=%d\n"
			"modernControls=%d\n"
			"mouseSensitivity=%.3f\n"
			"stickSensitivity=%.3f\n"
			"cameraDistScale=%.3f\n"
			"autoReload=%d\n"
			"autoDrawOnFire=%d\n"
			"easyShoot=%d\n"
			"stepInShooting=%d\n"
			"gamepadRumble=%d\n"
			"rumbleStrength=%d\n"
			"musicVolume=%d\n"
			"sfxVolume=%d\n"
			"voiceVolume=%d\n"
			"subtitles=%d\n"
			"autoSaveOnLevel=%d\n"
			"skillLevel=%d\n",
			s.shadingMode,
			s.videoFilter,
			s.linearTextures ? 1 : 0,
			s.fog ? 1 : 0,
			s.dynamicLights ? 1 : 0,
			s.fovDeg,
			s.crosshair ? 1 : 0,
			s.modernControls ? 1 : 0,
			s.mouseSensitivity,
			s.stickSensitivity,
			s.cameraDistScale,
			s.autoReload ? 1 : 0,
			s.autoDrawOnFire ? 1 : 0,
			s.easyShoot ? 1 : 0,
			s.stepInShooting ? 1 : 0,
			s.gamepadRumble ? 1 : 0,
			s.rumbleStrength,
			s.musicVolume,
			s.sfxVolume,
			s.voiceVolume,
			s.subtitles ? 1 : 0,
			s.autoSaveOnLevel ? 1 : 0,
			s.skillLevel
		);
		if (len > 0) {
			fwrite(buf, 1, (size_t)len, fp);
		}
		fclose(fp);
		_needsBrowserSync = true;
	}
	virtual int dumpLevelTextures() {
		if (!_render) return 0;
		const int count = _render->dumpActiveTexturesToMods();
		_needsBrowserSync = true;
		char msg[128];
		if (count > 0) {
			snprintf(msg, sizeof(msg), "Dumped %d textures to mods/dumped_textures/", count);
			pushToast(msg, kToastSuccess);
		} else {
			pushToast("No active level textures to dump yet", kToastWarning);
		}
		return count;
	}
	virtual void reloadModTextures() {
		if (!_render || !_g) return;
		_render->flushCachedTextures();
		_g->updatePalette();
		pushToast("Texture cache flushed — HD mod overrides reloaded", kToastInfo);
	}
};

extern "C" {
	GameStub *GameStub_create() {
		return new GameStub_F2B;
	}
}
