/*
 * Fade To Black engine rewrite
 * Copyright (C) 2006-2012 Gregory Montoir (cyx@users.sourceforge.net)
 */

#include "game.h"
#include "render.h"

enum {
	kOptionSave = 0,
	kOptionLoad,
	kOptionDifficulty,
	kOptionOptions,
	kOptionRestart,
	kOptionQuit,
	kOptionCount
};

static const int kMsgMenuSave = 51;
static const int kMsgMenuCancel = 55;
static const int kMsgMenuLoad = 56;

static const char *kMenuFnTga_s = "f2bgl-freesav%d.tga";

static const char *kSkillLabels[3] = {
	"< EASY >",
	"< NORMAL >",
	"< HARD >",
};

static int _currentOption = kOptionSave;

static int _rotateDirection;
static int _rotateTargetPitch;

static bool _resumeMusic;

static struct SaveLoadTexture {
	int16_t texKey;
	int w, h;
	const uint8_t *data;
} _saveLoadTexture;

static struct {
	int num;
	bool used;
	char description[256];
	SaveLoadTexture texture;
	uint8_t *screenshotData;
} _saveLoadSlots[kSaveLoadSlots];

void Game::resetObjectAnim(GameObject *o) {
	GameObjectAnimation *anim = &o->anim;
	anim->aniheadData = _res.getData(kResType_ANI, anim->animKey, "ANIHEAD");
	anim->currentAnimKey = _res.getChild(kResType_ANI, anim->animKey);
	anim->anikeyfData = _res.getData(kResType_ANI, anim->currentAnimKey, "ANIKEYF");
	anim->framesCount = 0;
	anim->ticksCount = 0;
}

void Game::initMenu() {
	_menuRequestAction = kMenuActionNone;
	_menuDifficultyChanged = false;
	_rotateDirection = 0;
	setPalette(_roomsTable[_objectsPtrTable[kObjPtrConrad]->room].palKey);
	GameObject *o = _objectsPtrTable[kObjPtrSaveloadOption];
	resetObjectAnim(o);
	o->specialData[1][20] = (_currentOption == kOptionLoad) ? 1 : 0;
	loadMenuObjectMesh(o, o->anim.currentAnimKey);
	o->specialData[1][9] = 16;
	SceneObject *so = &_sceneObjectsTable[0];
	so->o = o;
	so->x =    0;
	so->y = -(38 << kPosShift);
	so->z =   56 << kPosShift;
	so->pitch = 512;

	assert(kSaveLoadSlots == 8);
	static const uint8_t texIndexLut[] = { 7, 6, 5, 4, 3, 2, 1, 0 };

	// enumerate the saves
	memset(_saveLoadSlots, 0, sizeof(_saveLoadSlots));
	for (int i = 1; i < kSaveLoadSlots; ++i) {
		_saveLoadSlots[i].num = -i;
		_saveLoadSlots[i].used = hasSavedGameState(_saveLoadSlots[i].num);
		snprintf(_saveLoadSlots[i].description, sizeof(_saveLoadSlots[i].description), "freesav%d", i);
		if (_saveLoadSlots[i].used) {
			char filename[32];
			snprintf(filename, sizeof(filename), kMenuFnTga_s, i);
			_saveLoadSlots[i].screenshotData = loadTGA(filename, &_saveLoadSlots[i].texture.w, &_saveLoadSlots[i].texture.h);
			_saveLoadSlots[i].texture.data = _saveLoadSlots[i].screenshotData;
			if (_saveLoadSlots[i].texture.data && _saveLoadSlots[i].texture.w > 0 && _saveLoadSlots[i].texture.h > 0) {
				_render->prepareTextureRgb(_saveLoadSlots[i].texture.data, _saveLoadSlots[i].texture.w, _saveLoadSlots[i].texture.h, kSaveLoadTexKey + texIndexLut[i]);
			}
		}
		_saveLoadSlots[i].texture.texKey = kSaveLoadTexKey + texIndexLut[i];
	}
	// current game state screenshot
	_saveLoadTexture.data = _render->captureScreen(&_saveLoadTexture.w, &_saveLoadTexture.h);
	_render->prepareTextureRgb(_saveLoadTexture.data, _saveLoadTexture.w, _saveLoadTexture.h, kSaveLoadTexKey + texIndexLut[0]);

	_snd.playMidi("savemap.xmi");
	_resumeMusic = true;
}

void Game::finiMenu() {
	for (int i = 0; i < kSaveLoadSlots; ++i) {
		_render->releaseTexture(kSaveLoadTexKey + i); // should be texIndexLut[i] but equivalent as the loop iterates from 0 to 7
		free(_saveLoadSlots[i].screenshotData);
		memset(&_saveLoadSlots[i].texture, 0, sizeof(_saveLoadSlots[i].texture));
	}
	if (_resumeMusic && _snd._musicKey > 0) {
		_snd.playMidi(_objectsPtrTable[kObjPtrWorld]->objKey, _snd._musicKey);
	} else {
		_snd._mix.stopXmi();
	}
}

void Game::loadMenuObjectMesh(GameObject *o, int16_t key) {
	SceneObject *so = &_sceneObjectsTable[0];
	key = _res.getChild(kResType_ANI, key);
	const uint8_t *p_anifram = _res.getData(kResType_ANI, key, "ANIFRAM");
	if (p_anifram[2] == 9) {
		uint8_t *p_poly3d;
		uint8_t *p_form3d = initMesh(kResType_F3D, READ_LE_UINT16(p_anifram), &so->verticesData, &so->polygonsData, o, &p_poly3d, &o->specialData[1][20]);
		so->verticesCount = READ_LE_UINT16(p_form3d + 18);
		// find texture ids for save states screenshots
		int textureIdCount = 0;
		const uint8_t *polygonsData = so->polygonsData;
		int count = *polygonsData++;
		assert((count & 0x80) == 0);
		while (count != 0) {
			const int color = READ_LE_UINT16(polygonsData); polygonsData += 2;
			const int indexSize = (count & 0x40) != 0 ? 1 : 2;
			polygonsData += ((count & 15) + 1) * indexSize;
			if (((color >> 8) & 31) == 12) {
				_saveLoadTextureIdTable[textureIdCount] = (color & 255);
				++textureIdCount;
				if (textureIdCount >= kSaveLoadSlots) {
					break;
				}
			}
			count = *polygonsData++;
		}
	}
}

static void stepOption(GameObject *o, int delta) {
	_currentOption = (_currentOption + delta + kOptionCount) % kOptionCount;
	o->specialData[1][20] = (_currentOption == kOptionLoad) ? 1 : 0;
}

static int getSaveSlot(int pitch) {
	return ((pitch + 512) & 1023) / (1024 / kSaveLoadSlots);
}

static bool pointerTap(const PlayerInput &inp, int x, int y, int w, int h) {
	if (!inp.pointers[0][0].down && inp.pointers[0][1].down) {
		if (inp.pointers[0][0].x >= x && inp.pointers[0][0].x < x + w) {
			if (inp.pointers[0][0].y >= y && inp.pointers[0][0].y < y + h) {
				return true;
			}
		}
	}
	return false;
}

bool Game::doMenu() {
	_render->clearScreen();
	_render->setupProjection(kProjMenu);
	_render->setIgnoreDepth(false);

	SceneObject *so = &_sceneObjectsTable[0];
	_render->beginObjectDraw(so->x, so->y, so->z, so->pitch, kPosShift);
	drawSceneObjectMesh(so);
	_render->endObjectDraw();

	_render->setupProjection(kProj2D);

	GameObject *o = _objectsPtrTable[kObjPtrSaveloadOption];

	// ---- Top Header (Current Option Title) ----
	const char *titleStr = nullptr;
	int titleFont = kFontNormale;
	if (_currentOption == kOptionSave || _currentOption == kOptionLoad) {
		if (getMessage(_objectsPtrTable[kObjPtrWorld]->objKey, _currentOption == kOptionLoad ? kMsgMenuLoad : kMsgMenuSave, &_tmpMsg)) {
			titleStr = (const char *)_tmpMsg.data;
			titleFont = _tmpMsg.font;
		}
	} else {
		static const char *kExtraTitles[] = {
			"SAVE",
			"LOAD",
			"DIFFICULTY",
			"OPTIONS (F10)",
			"RESTART LEVEL",
			"QUIT GAME",
		};
		titleStr = kExtraTitles[_currentOption];
		titleFont = kFontNormale;
	}
	if (titleStr) {
		memset(&_drawCharBuf, 0, sizeof(_drawCharBuf));
		int w, h;
		getStringRect(titleStr, titleFont, &w, &h);
		const int x = (kScreenWidth - w) / 2;
		const int y = 8;
		drawString(x, y, titleStr, titleFont, 0);
		if (pointerTap(inp, x - 20, y - 4, w + 40, h + 10)) {
			stepOption(o, 1);
			loadMenuObjectMesh(o, o->anim.currentAnimKey);
			_snd.playSfx(_objectsPtrTable[kObjPtrWorld]->objKey, _res._sndKeysTable[4]);
		}
	}

	// Subtle step indicator & hint below header
	{
		char hint[64];
		if (_currentOption == kOptionSave || _currentOption == kOptionLoad) {
			snprintf(hint, sizeof(hint), "%d/%d  UP/DN: MENU  LT/RT: SLOT", _currentOption + 1, (int)kOptionCount);
		} else if (_currentOption == kOptionDifficulty) {
			snprintf(hint, sizeof(hint), "%d/%d  UP/DN: MENU  LT/RT: SKILL", _currentOption + 1, (int)kOptionCount);
		} else {
			snprintf(hint, sizeof(hint), "%d/%d  UP/DN: MENU  ENTER: OK", _currentOption + 1, (int)kOptionCount);
		}
		memset(&_drawCharBuf, 0, sizeof(_drawCharBuf));
		int hw, hh;
		getStringRect(hint, kFontMenuCart, &hw, &hh);
		drawString((kScreenWidth - hw) / 2, 24, hint, kFontMenuCart, 0);
	}

	// ---- Up / Down cycles through all 6 menu options ----
	if (inp.dirMask & kInputDirUp) {
		inp.dirMask &= ~kInputDirUp;
		stepOption(o, -1);
		loadMenuObjectMesh(o, o->anim.currentAnimKey);
		_rotateDirection = 0;
		_snd.playSfx(_objectsPtrTable[kObjPtrWorld]->objKey, _res._sndKeysTable[4]);
	}
	if (inp.dirMask & kInputDirDown) {
		inp.dirMask &= ~kInputDirDown;
		stepOption(o, 1);
		loadMenuObjectMesh(o, o->anim.currentAnimKey);
		_rotateDirection = 0;
		_snd.playSfx(_objectsPtrTable[kObjPtrWorld]->objKey, _res._sndKeysTable[4]);
	}

	// ---- Left / Right behavior per option ----
	const bool isSaveLoad = (_currentOption == kOptionSave || _currentOption == kOptionLoad);
	if (isSaveLoad) {
		// Snap pitch to nearest 128-unit slot face if returning from free-spinning extra option
		if (_rotateDirection == 0 && (so->pitch & 127) != 0) {
			so->pitch = ((so->pitch + 64) & ~127) & 1023;
		}
		if (_rotateDirection != 0) {
			so->pitch += o->specialData[1][9] * _rotateDirection;
			so->pitch &= 1023;
			if (so->pitch == _rotateTargetPitch) {
				_rotateDirection = 0;
			}
		} else {
			if ((inp.dirMask & kInputDirLeft) || pointerTap(inp, 0, 50, 64, 100)) {
				_rotateDirection = 1;
				_rotateTargetPitch = (so->pitch + 128) & 1023;
			}
			if ((inp.dirMask & kInputDirRight) || pointerTap(inp, 256, 50, 64, 100)) {
				_rotateDirection = -1;
				_rotateTargetPitch = (so->pitch - 128) & 1023;
			}
		}
	} else {
		// Smooth ambient rotation of the 3D octagon on non-slot pages
		so->pitch = (so->pitch + 4) & 1023;
		if (_currentOption == kOptionDifficulty) {
			if ((inp.dirMask & kInputDirLeft) || pointerTap(inp, 0, 50, 64, 100)) {
				inp.dirMask &= ~kInputDirLeft;
				_skillLevel = (_skillLevel + 2) % 3;
				_menuDifficultyChanged = true;
				_snd.playSfx(_objectsPtrTable[kObjPtrWorld]->objKey, _res._sndKeysTable[5]);
			}
			if ((inp.dirMask & kInputDirRight) || pointerTap(inp, 256, 50, 64, 100)) {
				inp.dirMask &= ~kInputDirRight;
				_skillLevel = (_skillLevel + 1) % 3;
				_menuDifficultyChanged = true;
				_snd.playSfx(_objectsPtrTable[kObjPtrWorld]->objKey, _res._sndKeysTable[5]);
			}
		}
	}

	const int saveSlot = getSaveSlot(so->pitch);
	bool selectItem = false;

	// ---- Bottom Action Label ----
	memset(&_drawCharBuf, 0, sizeof(_drawCharBuf));
	const char *bottomStr = nullptr;
	int bottomFont = kFontNormale;
	if (isSaveLoad) {
		if (saveSlot == 0) {
			if (getMessage(_objectsPtrTable[kObjPtrWorld]->objKey, kMsgMenuCancel, &_tmpMsg)) {
				bottomStr = (const char *)_tmpMsg.data;
				bottomFont = _tmpMsg.font;
			}
		} else {
			bottomStr = _saveLoadSlots[saveSlot].description;
			bottomFont = kFontNormale;
		}
	} else if (_currentOption == kOptionDifficulty) {
		bottomStr = kSkillLabels[CLIP(_skillLevel, 0, 2)];
	} else if (_currentOption == kOptionOptions) {
		bottomStr = "OPEN REMASTER OPTIONS (F10)";
	} else if (_currentOption == kOptionRestart) {
		bottomStr = "PRESS ENTER TO RESTART LEVEL";
	} else if (_currentOption == kOptionQuit) {
#ifdef __EMSCRIPTEN__
		bottomStr = "RESUME GAME (CLOSE TAB TO QUIT)";
#else
		bottomStr = "PRESS ENTER TO QUIT";
#endif
	}

	if (bottomStr) {
		int w, h;
		getStringRect(bottomStr, bottomFont, &w, &h);
		const int x = (kScreenWidth - w) / 2;
		const int y = kScreenHeight / 2 + 80;
		drawString(x, y, bottomStr, bottomFont, 0);
		if (pointerTap(inp, x - 16, y - 4, w + 32, h + 10)) {
			selectItem = true;
		}
	}

	if (inp.ctrlKey) {
		inp.ctrlKey = false;
		selectItem = true;
	}
	if (inp.enterKey) {
		inp.enterKey = false;
		selectItem = true;
	}
	if (inp.spaceKey) {
		inp.spaceKey = false;
		selectItem = true;
	}

	if (selectItem) {
		switch (_currentOption) {
		case kOptionSave:
			if (saveSlot == 0) { // cancel
				return false;
			} else {
				saveGameState(_saveLoadSlots[saveSlot].num);
				char filename[32];
				snprintf(filename, sizeof(filename), kMenuFnTga_s, saveSlot);
				saveTGA(filename, _saveLoadTexture.data, _saveLoadTexture.w, _saveLoadTexture.h, true);
				setGameStateSave(saveSlot);
				return false;
			}
		case kOptionLoad:
			if (saveSlot == 0) { // cancel
				return false;
			} else if (_saveLoadSlots[saveSlot].used) {
				loadGameState(_saveLoadSlots[saveSlot].num);
				setGameStateLoad(saveSlot);
				_resumeMusic = false;
				return false;
			}
			break;
		case kOptionDifficulty:
			_skillLevel = (_skillLevel + 1) % 3;
			_menuDifficultyChanged = true;
			_snd.playSfx(_objectsPtrTable[kObjPtrWorld]->objKey, _res._sndKeysTable[5]);
			break;
		case kOptionOptions:
			_menuRequestAction = kMenuActionOpenOptions;
			return false;
		case kOptionRestart:
			_menuRequestAction = kMenuActionRestartLevel;
			_resumeMusic = false;
			return false;
		case kOptionQuit:
			_menuRequestAction = kMenuActionQuit;
			return false;
		}
	}

	return true;
}
