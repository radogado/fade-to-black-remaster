/*
 * Fade To Black engine rewrite
 * Copyright (C) 2006-2012 Gregory Montoir (cyx@users.sourceforge.net)
 */

#ifndef STUB_H__
#define STUB_H__

struct StubMixProc {
	void (*proc)(void *data, uint8_t *buf, int size);
	void *data;
};

enum {
	kKeyCodeLeft = 1,
	kKeyCodeRight,
	kKeyCodeUp,
	kKeyCodeDown,
	kKeyCodeAlt,     // toggle gun mode
	kKeyCodeCtrl,    // shoot
	kKeyCodeShift,   // walk
	kKeyCodeSpace,   // activate
	kKeyCodeReturn,  // reload gun
	kKeyCodeTab,     // change inventory category
	kKeyCodeEscape,  // menu
	kKeyCodeI,       // inventory
	kKeyCodeJ,       // jump
	kKeyCodeU,       // use
	kKeyCode1,       // item #1
	kKeyCode2,       // item #2
	kKeyCode3,       // item #3
	kKeyCode4,       // item #4
	kKeyCode5,       // item #5
	kKeyCodePageUp,   // foot step
	kKeyCodePageDown, // back foot step
	kKeyCodeFarNear,
	kKeyCodeCheatLifeCounter,
	kKeyCodeToggleFog,
	kKeyCodeToggleGouraudShading,
	kKeyCodeToggleModernControls,
	kKeyCodeFovDecrease,
	kKeyCodeFovIncrease,
};

enum {
	kDisplayModeWindow,
	kDisplayModeFullscreen,
};

enum {
	kToastInfo = 0,
	kToastSuccess = 1,
	kToastWarning = 2,
};

struct RemasterSettings {
	// Graphics
	int shadingMode;        // 0 = Flat Unlit, 1 = Crisp Faceted Vector, 2 = Smooth Gouraud
	int videoFilter;        // 0 = Crisp Pixel, 1 = Smooth Bilinear, 2 = Retro CRT Scanlines
	bool linearTextures;    // false = Nearest (crisp pixel art), true = Linear (smooth)
	bool fog;
	bool dynamicLights;
	int fovDeg;             // 65..120
	bool crosshair;
	// Controls
	bool modernControls;
	float mouseSensitivity; // 0.25..2.50 (1.0 default)
	float stickSensitivity; // 0.25..2.50 (1.0 default)
	float cameraDistScale;  // 0.75..1.40 (1.0 default)
	bool autoReload;
	bool autoDrawOnFire;
	bool easyShoot;
	bool stepInShooting;
	bool gamepadRumble;
	int rumbleStrength;     // 0..100%
	// Audio (0..100%)
	int musicVolume;
	int sfxVolume;
	int voiceVolume;
	bool subtitles;
	// QoL
	bool autoSaveOnLevel;
	int skillLevel;         // 0 = Easy, 1 = Normal, 2 = Hard
	// Read-only telemetry
	int currentLevel;
	int fps;
	bool inGameplay;
	int moddedTextureCount;
};

struct GameStub {
	virtual ~GameStub() {}
	virtual int setArgs(int argc, char *argv[]) = 0;
	virtual int getDisplayMode() = 0;
	virtual float getAspectRatio(bool widescreen) = 0;
	virtual bool hasCursor() = 0;
	virtual int init() = 0;
	virtual void quit() = 0;
	virtual StubMixProc getMixProc(int rate, int fmt, void (*lock)(int)) = 0;
	virtual void queueKeyInput(int keycode, int pressed) = 0;
	virtual void queueTouchInput(int pointer, int x, int y, int down) = 0;
	virtual void queueAnalogMove(float moveX, float moveY) = 0;
	virtual void queueLookDelta(float deltaX, float deltaY) = 0;
	virtual bool wantsPointerLock() = 0;
	virtual bool isHighFpsRenderState() = 0;
	virtual bool isModernControlsEnabled() = 0;
	virtual void doTick(unsigned int ticks) = 0;
	virtual void initGL(int w, int h, float *ar) = 0;
	virtual void drawGL(float interpAlpha) = 0;
	virtual void loadState(int slot) = 0;
	virtual void saveState(int slot) = 0;
	virtual void takeScreenshot() = 0;
	virtual bool shouldVibrate() = 0;
	virtual bool popRumble(float *lowFreq, float *highFreq, int *durationMs) = 0;
	virtual const char *getSavePath() = 0;
	virtual void getSettings(RemasterSettings *out) = 0;
	virtual void applySettings(const RemasterSettings *in) = 0;
	virtual void warpToLevel(int levelNum) = 0;
	virtual bool hasAutoSave() = 0;
	virtual void loadAutoSave() = 0;
	virtual bool hasQuickSave(int slot) = 0;
	virtual bool popToast(char *buf, int bufSize, int *outKind) = 0;
	virtual bool popNeedsBrowserSync() = 0;
	virtual int popMenuHostAction() = 0;
	virtual void loadRemasterConfig() = 0;
	virtual void saveRemasterConfig() = 0;
	virtual int dumpLevelTextures() = 0;
	virtual void reloadModTextures() = 0;
};

extern "C" {
	GameStub *GameStub_create();
}

#endif // STUB_H__
