/*
 * Fade To Black Remaster — Dear ImGui HUD Toasts & F10 Options Menu
 * Cross-platform: OpenGL 3.3 Core (Desktop) & WebGL 2.0 / GLES 3.0 (Emscripten)
 */

#include "overlay_ui.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <emscripten/html5.h>
#endif

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

namespace {

struct ActiveToast {
	std::string text;
	int kind;
	float age;
	float duration;
};

static const char *kLevelNames[13] = {
	"Level 1  - Prison",
	"Level 2a - Morph Base A",
	"Level 2b - Morph Base B",
	"Level 2c - Morph Base C",
	"Level 3  - Ancient Ruins",
	"Level 4a - Pyramid A",
	"Level 4b - Pyramid B",
	"Level 4c - Pyramid C",
	"Level 5a - Master Base A",
	"Level 5b - Master Base B",
	"Level 5c - Master Base C",
	"Level 6a - Morph Ship A",
	"Level 6b - Morph Ship B",
};

static const char *kShadingNames[3] = {
	"Flat Unlit (Classic Retro)",
	"Crisp Faceted Vector (Recommended)",
	"Smooth Gouraud"
};

static const char *kVideoFilterNames[3] = {
	"Crisp Pixel (Nearest)",
	"Smooth Bilinear (Recommended)",
	"Retro CRT Scanlines"
};

static bool gInitialized = false;
static bool gMenuOpen = false;
static int gSelectedWarpLevel = 0;
static float gUiScale = 1.0f;
static std::vector<ActiveToast> gToasts;

// Interactive keybind / gamepad capture state
static int gCaptureMode = 0;        // 0 = none, 1 = keyboard, 2 = gamepad
static int gCaptureKeyCode = 0;
static const char *gCaptureActionLabel = "";
static bool gCaptureCompleted = false;
static int gCapturedCode = 0;       // SDL_Scancode or SDL_GameControllerButton
static int gCapturedKind = 0;       // 1 = keyboard, 2 = gamepad

struct RebindRow {
	const char *label;
	int keyCode;
};

static const RebindRow kRebindRows[] = {
	{ "Draw / Holster Gun",        kKeyCodeAlt },
	{ "Fire Weapon",               kKeyCodeCtrl },
	{ "Activate / Interact",       kKeyCodeSpace },
	{ "Walk / Strafe Modifier",    kKeyCodeShift },
	{ "Reload Weapon",             kKeyCodeReturn },
	{ "Jump",                      kKeyCodeJ },
	{ "Use Equipped Item",         kKeyCodeU },
	{ "Open Inventory",            kKeyCodeI },
	{ "Cycle Inventory Category",  kKeyCodeTab },
	{ "Original Game Menu",        kKeyCodeEscape },
	{ "Step Forward",              kKeyCodePageUp },
	{ "Step Backward",             kKeyCodePageDown },
	{ "Quick Item 1",              kKeyCode1 },
	{ "Quick Item 2",              kKeyCode2 },
	{ "Quick Item 3",              kKeyCode3 },
	{ "Quick Item 4",              kKeyCode4 },
	{ "Quick Item 5",              kKeyCode5 },
};
static const int kRebindRowCount = (int)(sizeof(kRebindRows) / sizeof(kRebindRows[0]));

static float computeUiScale() {
#ifdef __EMSCRIPTEN__
	double dpr = emscripten_get_device_pixel_ratio();
	if (dpr < 1.0) dpr = 1.0;
	if (dpr > 2.0) dpr = 2.0;
	return (float)dpr;
#else
	return 1.0f;
#endif
}

static void applyCyberTheme() {
	ImGuiStyle &style = ImGui::GetStyle();
	style.WindowRounding = 8.0f;
	style.FrameRounding = 5.0f;
	style.PopupRounding = 6.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 5.0f;
	style.ScrollbarRounding = 6.0f;
	style.WindowBorderSize = 1.0f;
	style.FrameBorderSize = 1.0f;
	style.WindowPadding = ImVec2(16.0f, 14.0f);
	style.FramePadding = ImVec2(8.0f, 5.0f);
	style.ItemSpacing = ImVec2(10.0f, 8.0f);

	ImVec4 *c = style.Colors;
	c[ImGuiCol_Text]                 = ImVec4(0.90f, 0.94f, 0.98f, 1.00f);
	c[ImGuiCol_TextDisabled]         = ImVec4(0.52f, 0.60f, 0.70f, 1.00f);
	c[ImGuiCol_WindowBg]             = ImVec4(0.05f, 0.08f, 0.13f, 0.93f);
	c[ImGuiCol_ChildBg]              = ImVec4(0.07f, 0.11f, 0.17f, 0.70f);
	c[ImGuiCol_PopupBg]              = ImVec4(0.06f, 0.10f, 0.16f, 0.96f);
	c[ImGuiCol_Border]               = ImVec4(0.16f, 0.36f, 0.54f, 0.80f);
	c[ImGuiCol_BorderShadow]         = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
	c[ImGuiCol_FrameBg]              = ImVec4(0.10f, 0.16f, 0.25f, 0.90f);
	c[ImGuiCol_FrameBgHovered]       = ImVec4(0.14f, 0.24f, 0.37f, 1.00f);
	c[ImGuiCol_FrameBgActive]        = ImVec4(0.18f, 0.32f, 0.48f, 1.00f);
	c[ImGuiCol_TitleBg]              = ImVec4(0.06f, 0.11f, 0.18f, 1.00f);
	c[ImGuiCol_TitleBgActive]        = ImVec4(0.07f, 0.16f, 0.26f, 1.00f);
	c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.05f, 0.08f, 0.13f, 0.85f);
	c[ImGuiCol_CheckMark]            = ImVec4(0.22f, 0.78f, 0.98f, 1.00f);
	c[ImGuiCol_SliderGrab]           = ImVec4(0.18f, 0.72f, 0.94f, 1.00f);
	c[ImGuiCol_SliderGrabActive]     = ImVec4(0.32f, 0.85f, 1.00f, 1.00f);
	c[ImGuiCol_Button]               = ImVec4(0.11f, 0.22f, 0.35f, 0.95f);
	c[ImGuiCol_ButtonHovered]        = ImVec4(0.16f, 0.36f, 0.56f, 1.00f);
	c[ImGuiCol_ButtonActive]         = ImVec4(0.12f, 0.52f, 0.76f, 1.00f);
	c[ImGuiCol_Header]               = ImVec4(0.12f, 0.28f, 0.44f, 0.85f);
	c[ImGuiCol_HeaderHovered]        = ImVec4(0.16f, 0.38f, 0.58f, 0.95f);
	c[ImGuiCol_HeaderActive]         = ImVec4(0.18f, 0.48f, 0.72f, 1.00f);
	c[ImGuiCol_Separator]            = ImVec4(0.18f, 0.32f, 0.48f, 0.65f);
	c[ImGuiCol_Tab]                  = ImVec4(0.08f, 0.15f, 0.24f, 0.90f);
	c[ImGuiCol_TabHovered]           = ImVec4(0.15f, 0.35f, 0.54f, 1.00f);
	c[ImGuiCol_TabSelected]          = ImVec4(0.12f, 0.42f, 0.64f, 1.00f);
	c[ImGuiCol_TabSelectedOverline]  = ImVec4(0.22f, 0.78f, 0.98f, 1.00f);
}

static void renderToasts(float deltaSec) {
	if (gToasts.empty()) {
		return;
	}
	for (size_t i = 0; i < gToasts.size(); ) {
		gToasts[i].age += deltaSec;
		if (gToasts[i].age >= gToasts[i].duration) {
			gToasts.erase(gToasts.begin() + i);
		} else {
			++i;
		}
	}
	if (gToasts.empty()) {
		return;
	}

	const ImGuiIO &io = ImGui::GetIO();
	const float sc = gUiScale;
	const float marginX = 16.0f * sc;
	float curY = 16.0f * sc;

	for (size_t i = 0; i < gToasts.size(); ++i) {
		const ActiveToast &t = gToasts[i];
		float alpha = 1.0f;
		if (t.age < 0.16f) {
			alpha = t.age / 0.16f;
		} else if (t.age > t.duration - 0.45f) {
			alpha = (t.duration - t.age) / 0.45f;
		}
		if (alpha < 0.0f) alpha = 0.0f;
		if (alpha > 1.0f) alpha = 1.0f;

		const float slideOffset = (t.age < 0.16f) ? ((1.0f - alpha) * 18.0f) : 0.0f;

		ImVec4 accent(0.22f, 0.78f, 0.98f, alpha); // cyan info
		if (t.kind == kToastSuccess) {
			accent = ImVec4(0.28f, 0.86f, 0.50f, alpha); // green
		} else if (t.kind == kToastWarning) {
			accent = ImVec4(0.96f, 0.66f, 0.18f, alpha); // amber
		}

		ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - marginX + slideOffset, curY), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
		ImGui::SetNextWindowBgAlpha(0.86f * alpha);

		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f * sc);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * sc, 8.0f * sc));
		ImGui::PushStyleColor(ImGuiCol_Border, accent);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.08f, 0.13f, 0.92f));

		char winName[32];
		snprintf(winName, sizeof(winName), "##f2b_toast_%d", (int)i);
		const ImGuiWindowFlags flags =
			ImGuiWindowFlags_NoDecoration |
			ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoSavedSettings |
			ImGuiWindowFlags_NoFocusOnAppearing |
			ImGuiWindowFlags_NoNav |
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoInputs;

		if (ImGui::Begin(winName, nullptr, flags)) {
			// Subtle colored indicator dot + crisp message
			ImGui::TextColored(accent, "[*]");
			ImGui::SameLine(0.0f, 8.0f);
			ImGui::TextUnformatted(t.text.c_str());
			curY += ImGui::GetWindowHeight() + 8.0f;
		}
		ImGui::End();

		ImGui::PopStyleColor(2);
		ImGui::PopStyleVar(3);
	}
}

static void renderOptionsMenu(GameStub *stub, int &saveSlot, bool isFullscreen, bool *outToggleFullscreen, bool *outRequestQuit, const OverlayHostCallbacks *host, OverlayUI *ui) {
	if (!gMenuOpen || !stub) {
		gCaptureMode = 0;
		gCaptureCompleted = false;
		return;
	}

	// Commit any completed keybind capture
	if (gCaptureCompleted && host) {
		char msg[128];
		if (gCapturedKind == 1 && host->rebindKeyboard) {
			host->rebindKeyboard(gCaptureKeyCode, gCapturedCode);
			const char *kname = SDL_GetScancodeName((SDL_Scancode)gCapturedCode);
			snprintf(msg, sizeof(msg), "Bound '%s' -> [%s]", gCaptureActionLabel, (kname && kname[0]) ? kname : "Key");
			if (ui) ui->pushToast(msg, kToastSuccess);
		} else if (gCapturedKind == 2 && host->rebindGamepad) {
			host->rebindGamepad(gCaptureKeyCode, gCapturedCode);
			const char *bname = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)gCapturedCode);
			snprintf(msg, sizeof(msg), "Bound '%s' -> Pad [%s]", gCaptureActionLabel, (bname && bname[0]) ? bname : "Btn");
			if (ui) ui->pushToast(msg, kToastSuccess);
		}
		gCaptureCompleted = false;
	}

	RemasterSettings s;
	memset(&s, 0, sizeof(s));
	stub->getSettings(&s);
	const RemasterSettings before = s;

	const ImGuiIO &io = ImGui::GetIO();
	const float sc = gUiScale;
	const float panelW = (io.DisplaySize.x < 620.0f * sc) ? (io.DisplaySize.x - 24.0f * sc) : (580.0f * sc);
	const float panelH = (io.DisplaySize.y < 590.0f * sc) ? (io.DisplaySize.y - 24.0f * sc) : (560.0f * sc);

	// Subtle full-screen dark backdrop behind options panel
	ImGui::GetBackgroundDrawList()->AddRectFilled(
		ImVec2(0.0f, 0.0f),
		io.DisplaySize,
		IM_COL32(4, 8, 16, 145)
	);

	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_Always);

	const ImGuiWindowFlags flags =
		ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings;

	bool openFlag = gMenuOpen;
	if (ImGui::Begin("FADE TO BLACK REMASTER  //  OPTIONS (F10)", &openFlag, flags)) {
		// Status header strip
		const char *lvlLabel = (s.currentLevel >= 0 && s.currentLevel < 13) ? kLevelNames[s.currentLevel] : "Cutscene / Intro";
		ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.98f, 1.0f), "%s", lvlLabel);
		ImGui::SameLine();
		char fpsText[32];
		snprintf(fpsText, sizeof(fpsText), "%d FPS", s.fps > 0 ? s.fps : (int)(io.Framerate + 0.5f));
		const float fpsW = ImGui::CalcTextSize(fpsText).x;
		ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - fpsW);
		ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "%s", fpsText);
		ImGui::Separator();

		const float footerHeight = 42.0f * sc;
		if (ImGui::BeginChild("##tabs_area", ImVec2(0.0f, -footerHeight), false)) {
			if (ImGui::BeginTabBar("##options_tabs")) {

				// ---- GRAPHICS TAB ----
				if (ImGui::BeginTabItem("Graphics")) {
					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "3D Vector & World Rendering");
					ImGui::Separator();

					ImGui::SetNextItemWidth(-1.0f);
					ImGui::Combo("##shading", &s.shadingMode, kShadingNames, 3);
					ImGui::TextDisabled("Shortcut: F2 cycles shading mode");
					ImGui::Spacing();

					ImGui::Checkbox("Atmospheric Distance Fog (F1)", &s.fog);
					ImGui::Checkbox("Real-Time Dynamic Point Lighting (Blaster / Shield / FX)", &s.dynamicLights);
					ImGui::Checkbox("Smooth 3D Wall/Floor Textures (Linear vs Crisp Pixel Art)", &s.linearTextures);
					ImGui::Checkbox("Modern Combat Crosshair (when weapon drawn)", &s.crosshair);
#ifndef __EMSCRIPTEN__
					bool fs = isFullscreen;
					if (ImGui::Checkbox("Borderless Fullscreen Window (F11 / Alt+Enter)", &fs)) {
						if (outToggleFullscreen) *outToggleFullscreen = true;
					}
#else
					(void)isFullscreen;
					(void)outToggleFullscreen;
#endif
					ImGui::Spacing();

					ImGui::Text("Cutscene & 2D Video Filter (.CIN / Menus)");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::Combo("##vidfilter", &s.videoFilter, kVideoFilterNames, 3);
					ImGui::Spacing();

					ImGui::Text("Field of View (Shortcuts: [ / ])");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderInt("##fov", &s.fovDeg, 65, 120, "%d deg");
					ImGui::Spacing();

					ImGui::TextDisabled("Renderer: Unified GL 3.3 Core / WebGL 2.0  |  4x MSAA  |  Hor+ Widescreen");
					ImGui::EndTabItem();
				}

				// ---- CONTROLS TAB ----
				if (ImGui::BeginTabItem("Controls")) {
					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Movement & Camera");
					ImGui::Separator();

					ImGui::Checkbox("Modern Camera-Relative Controls & Mouse/Twin-Stick Look (F3)", &s.modernControls);
					ImGui::Spacing();

					ImGui::Text("Mouse Look Sensitivity");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderFloat("##mouse_sens", &s.mouseSensitivity, 0.20f, 2.50f, "%.2fx");

					ImGui::Text("Gamepad Right-Stick Sensitivity");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderFloat("##stick_sens", &s.stickSensitivity, 0.25f, 2.50f, "%.2fx");

					ImGui::Text("Modern Follow Camera Distance");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderFloat("##cam_dist", &s.cameraDistScale, 0.75f, 1.40f, "%.2fx");

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Combat Quality-of-Life");
					ImGui::Separator();
					ImGui::Checkbox("Auto-Draw Gun When Firing While Holstered", &s.autoDrawOnFire);
					ImGui::Checkbox("Auto-Reload Weapon", &s.autoReload);
					ImGui::Checkbox("Fire with Shoot / Activate", &s.easyShoot);
					ImGui::Checkbox("Step Forward/Back While Aiming", &s.stepInShooting);

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Gamepad Haptics & Rumble");
					ImGui::Separator();
					const char *padName = (host && host->getControllerName) ? host->getControllerName() : nullptr;
					if (padName && padName[0]) {
						ImGui::TextColored(ImVec4(0.30f, 0.88f, 0.52f, 1.0f), "Connected: %s", padName);
					} else {
						ImGui::TextDisabled("No gamepad detected (connect any Xbox/PlayStation/Switch controller)");
					}
					ImGui::Checkbox("Enable Rumble (Blaster Recoil, Shield/Body Hits, Explosions)", &s.gamepadRumble);
					if (!s.gamepadRumble) ImGui::BeginDisabled();
					ImGui::SetNextItemWidth(-125.0f * sc);
					ImGui::SliderInt("##rumble_str", &s.rumbleStrength, 0, 100, "Strength: %d%%");
					ImGui::SameLine();
					if (ImGui::Button("Test Rumble", ImVec2(-1.0f, 0.0f))) {
						if (host && host->testRumble) {
							host->testRumble();
						}
					}
					if (!s.gamepadRumble) ImGui::EndDisabled();

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Quick Reference");
					ImGui::Separator();
					ImGui::BulletText("WASD / Left Stick: Move & Strafe   |   Click Canvas: Mouse Look");
					ImGui::BulletText("LMB / RT / Ctrl: Shoot (Auto-Draws)   |   RMB / LT / F / Alt: Draw or Holster");
					ImGui::BulletText("E / Space: Activate   |   J: Jump   |   I: Inventory   |   U: Use   |   R: Reload");
					ImGui::BulletText("F5 / F9: Quick Save / Load   |   +/-: Change Slot   |   Esc: Original Menu");
					ImGui::EndTabItem();
				}

				// ---- KEYBINDS TAB ----
				if (ImGui::BeginTabItem("Keybinds")) {
					ImGui::Spacing();
					if (gCaptureMode == 1) {
						ImGui::TextColored(ImVec4(0.98f, 0.78f, 0.22f, 1.0f),
							"Listening for KEYBOARD key for '%s'... (Press Esc to cancel)", gCaptureActionLabel);
					} else if (gCaptureMode == 2) {
						ImGui::TextColored(ImVec4(0.98f, 0.78f, 0.22f, 1.0f),
							"Listening for GAMEPAD button for '%s'... (Press Esc to cancel)", gCaptureActionLabel);
					} else {
						ImGui::TextDisabled("Click any Keyboard or Gamepad button to rebind. Saved to saves/controls.cfg.");
					}
					ImGui::Spacing();

					if (ImGui::BeginTable("##keybinds_table", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
						ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 1.35f);
						ImGui::TableSetupColumn("Keyboard", ImGuiTableColumnFlags_WidthStretch, 1.0f);
						ImGui::TableSetupColumn("Gamepad", ImGuiTableColumnFlags_WidthStretch, 0.9f);
						ImGui::TableHeadersRow();

						for (int i = 0; i < kRebindRowCount; ++i) {
							const RebindRow &row = kRebindRows[i];
							ImGui::TableNextRow();

							ImGui::TableSetColumnIndex(0);
							ImGui::AlignTextToFramePadding();
							ImGui::TextUnformatted(row.label);

							ImGui::TableSetColumnIndex(1);
							char kbBuf[64] = "---";
							if (host && host->formatKeyboardBinding) {
								host->formatKeyboardBinding(row.keyCode, kbBuf, sizeof(kbBuf));
							}
							const bool capKb = (gCaptureMode == 1 && gCaptureKeyCode == row.keyCode);
							char kbBtnId[96];
							snprintf(kbBtnId, sizeof(kbBtnId), "%s##kb_%d", capKb ? "< Press Key... >" : kbBuf, row.keyCode);
							if (capKb) {
								ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.48f, 0.12f, 1.0f));
							}
							if (ImGui::Button(kbBtnId, ImVec2(-1.0f, 0.0f))) {
								gCaptureMode = 1;
								gCaptureKeyCode = row.keyCode;
								gCaptureActionLabel = row.label;
							}
							if (capKb) {
								ImGui::PopStyleColor();
							}

							ImGui::TableSetColumnIndex(2);
							char gpBuf[64] = "---";
							if (host && host->formatGamepadBinding) {
								host->formatGamepadBinding(row.keyCode, gpBuf, sizeof(gpBuf));
							}
							const bool capGp = (gCaptureMode == 2 && gCaptureKeyCode == row.keyCode);
							char gpBtnId[96];
							snprintf(gpBtnId, sizeof(gpBtnId), "%s##gp_%d", capGp ? "< Press Pad... >" : gpBuf, row.keyCode);
							if (capGp) {
								ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.48f, 0.12f, 1.0f));
							}
							if (ImGui::Button(gpBtnId, ImVec2(-1.0f, 0.0f))) {
								gCaptureMode = 2;
								gCaptureKeyCode = row.keyCode;
								gCaptureActionLabel = row.label;
							}
							if (capGp) {
								ImGui::PopStyleColor();
							}
						}
						ImGui::EndTable();
					}

					ImGui::Spacing();
					ImGui::TextDisabled("Movement always supports Arrow Keys, WASD, Left Stick, and D-Pad. Triggers: LT = Gun, RT = Shoot.");
					ImGui::Spacing();
					if (ImGui::Button("Reset Keybinds to Defaults")) {
						gCaptureMode = 0;
						if (host && host->resetKeybinds) {
							host->resetKeybinds();
							if (ui) ui->pushToast("Keybinds Reset to Modern Defaults", kToastInfo);
						}
					}
					ImGui::EndTabItem();
				}

				// ---- AUDIO TAB ----
				if (ImGui::BeginTabItem("Audio")) {
					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Volume Mixer");
					ImGui::Separator();

					ImGui::Text("Music Volume (SoundFont MIDI / XMI)");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderInt("##music_vol", &s.musicVolume, 0, 100, "%d%%");

					ImGui::Text("Sound Effects Volume");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderInt("##sfx_vol", &s.sfxVolume, 0, 100, "%d%%");

					ImGui::Text("Voice & Radio Volume");
					ImGui::SetNextItemWidth(-1.0f);
					ImGui::SliderInt("##voice_vol", &s.voiceVolume, 0, 100, "%d%%");

					ImGui::Spacing();
					ImGui::Checkbox("Display Cutscene Subtitles", &s.subtitles);
					ImGui::Spacing();
					if (ImGui::Button("Mute All")) {
						s.musicVolume = 0;
						s.sfxVolume = 0;
						s.voiceVolume = 0;
					}
					ImGui::SameLine();
					if (ImGui::Button("Restore 100%")) {
						s.musicVolume = 100;
						s.sfxVolume = 100;
						s.voiceVolume = 100;
					}
					ImGui::EndTabItem();
				}

				// ---- SAVES & LEVELS TAB ----
				if (ImGui::BeginTabItem("Saves & Levels")) {
					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Auto-Save Checkpoint");
					ImGui::Separator();
					ImGui::Checkbox("Auto-Save Checkpoint on Every Level Transition", &s.autoSaveOnLevel);
					const bool hasAuto = stub->hasAutoSave();
					if (!hasAuto) ImGui::BeginDisabled();
					if (ImGui::Button("Load Last Auto-Save Checkpoint", ImVec2(-1.0f, 0.0f))) {
						stub->loadAutoSave();
						openFlag = false;
					}
					if (!hasAuto) {
						ImGui::EndDisabled();
						ImGui::TextDisabled("No checkpoint saved yet (created automatically when entering a new level).");
					}

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Quick Save Slots (F5 / F9)");
					ImGui::Separator();

					ImGui::SetNextItemWidth(160.0f * sc);
					if (ImGui::SliderInt("Active Slot", &saveSlot, 1, 10, "Slot %d")) {
						if (saveSlot < 1) saveSlot = 1;
						if (saveSlot > 10) saveSlot = 10;
					}
					ImGui::SameLine();
					const bool slotExists = stub->hasQuickSave(saveSlot);
					if (slotExists) {
						ImGui::TextColored(ImVec4(0.30f, 0.88f, 0.52f, 1.0f), "[Saved]");
					} else {
						ImGui::TextDisabled("[Empty]");
					}

					if (!s.inGameplay) ImGui::BeginDisabled();
					if (ImGui::Button("Quick Save Now (F5)", ImVec2(180.0f * sc, 0.0f))) {
						stub->saveState(saveSlot);
						openFlag = false;
					}
					if (!s.inGameplay) ImGui::EndDisabled();
					ImGui::SameLine();
					if (!slotExists) ImGui::BeginDisabled();
					if (ImGui::Button("Quick Load Slot (F9)", ImVec2(180.0f * sc, 0.0f))) {
						stub->loadState(saveSlot);
						openFlag = false;
					}
					if (!slotExists) ImGui::EndDisabled();

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "Difficulty & Level Select");
					ImGui::Separator();
					static const char *kDiffItems[3] = { "Easy", "Normal", "Hard" };
					ImGui::SetNextItemWidth(160.0f * sc);
					ImGui::Combo("Difficulty", &s.skillLevel, kDiffItems, 3);
					ImGui::SameLine();
					if (s.currentLevel >= 0 && s.currentLevel < 13) {
						if (ImGui::Button("Restart Current Level")) {
							stub->warpToLevel(s.currentLevel);
							openFlag = false;
						}
					}
					ImGui::Spacing();
					ImGui::SetNextItemWidth(-140.0f * sc);
					ImGui::Combo("##warp_level", &gSelectedWarpLevel, kLevelNames, 13);
					ImGui::SameLine();
					if (ImGui::Button("Warp Now", ImVec2(-1.0f, 0.0f))) {
						stub->warpToLevel(gSelectedWarpLevel);
						openFlag = false;
					}

					ImGui::Spacing();
					if (ImGui::Button("Take Screenshot (T)")) {
						stub->takeScreenshot();
						openFlag = false;
					}
					ImGui::EndTabItem();
				}

				// ---- MODS & HD ASSETS TAB ----
				if (ImGui::BeginTabItem("Mods")) {
					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "External HD Textures & Custom Soundtrack Loader");
					ImGui::Separator();

					ImGui::Text("Active HD Texture Overrides Loaded: ");
					ImGui::SameLine();
					ImGui::TextColored(
						s.moddedTextureCount > 0 ? ImVec4(0.30f, 0.88f, 0.52f, 1.0f) : ImVec4(0.60f, 0.68f, 0.78f, 1.0f),
						"%d", s.moddedTextureCount
					);
					ImGui::Spacing();

					if (ImGui::Button("Dump Active Level Textures (PNG)", ImVec2(260.0f * sc, 0.0f))) {
						stub->dumpLevelTextures();
					}
					ImGui::SameLine();
					if (ImGui::Button("Reload Textures Live", ImVec2(-1.0f, 0.0f))) {
						stub->reloadModTextures();
					}
					ImGui::Spacing();

					ImGui::TextColored(ImVec4(0.65f, 0.78f, 0.92f, 1.0f), "How to Install Mod Overrides");
					ImGui::Separator();
					ImGui::BulletText("HD Textures: Place PNG/JPG/TGA files in saves/mods/textures/");
					ImGui::TextDisabled("    Filename format: tex_<key>.png  (use 'Dump Active Level Textures' above to export keys)");
					ImGui::Spacing();
					ImGui::BulletText("Custom Music: Place OGG Vorbis or 16-bit WAV in saves/mods/music/");
					ImGui::TextDisabled("    Filename format: <trackname>.ogg or .wav (e.g. l1susp1.ogg, savemap.ogg)");
					ImGui::TextDisabled("    Automatically loops and obeys the F10 Music Volume slider; other tracks use SoundFont MIDI.");
					ImGui::EndTabItem();
				}

				ImGui::EndTabBar();
			}
		}
		ImGui::EndChild();

		ImGui::Separator();
		if (ImGui::Button("Resume Game (F10 / Esc)", ImVec2(190.0f * sc, 0.0f))) {
			openFlag = false;
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset Defaults")) {
			s.shadingMode = 1;
			s.videoFilter = 1;
			s.linearTextures = false;
			s.fog = true;
			s.dynamicLights = true;
			s.fovDeg = 90;
			s.crosshair = true;
			s.modernControls = true;
			s.mouseSensitivity = 1.0f;
			s.stickSensitivity = 1.0f;
			s.cameraDistScale = 1.0f;
			s.autoReload = true;
			s.autoDrawOnFire = true;
			s.easyShoot = true;
			s.stepInShooting = true;
			s.gamepadRumble = true;
			s.rumbleStrength = 80;
			s.musicVolume = 100;
			s.sfxVolume = 100;
			s.voiceVolume = 100;
			s.subtitles = true;
			s.autoSaveOnLevel = true;
			s.skillLevel = 1;
		}
#ifndef __EMSCRIPTEN__
		ImGui::SameLine();
		const float quitW = 100.0f;
		ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - quitW);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.14f, 0.16f, 0.95f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.62f, 0.18f, 0.20f, 1.00f));
		if (ImGui::Button("Quit Game", ImVec2(quitW, 0.0f))) {
			if (outRequestQuit) *outRequestQuit = true;
			openFlag = false;
		}
		ImGui::PopStyleColor(2);
#else
		(void)outRequestQuit;
#endif
	}
	ImGui::End();

	// Apply & persist any changed settings immediately
	if (memcmp(&before, &s, sizeof(RemasterSettings)) != 0) {
		stub->applySettings(&s);
		stub->saveRemasterConfig();
	}

	gMenuOpen = openFlag;
}

} // namespace

bool OverlayUI::init(SDL_Window *window, SDL_GLContext glContext) {
	if (gInitialized) {
		return true;
	}
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = nullptr; // Don't clutter workspace with imgui.ini
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

	applyCyberTheme();
	gUiScale = computeUiScale();
	if (gUiScale != 1.0f) {
		ImGui::GetStyle().ScaleAllSizes(gUiScale);
		io.FontGlobalScale = gUiScale;
	}

	if (!ImGui_ImplSDL2_InitForOpenGL(window, glContext)) {
		ImGui::DestroyContext();
		return false;
	}
#ifdef __EMSCRIPTEN__
	const char *glslVersion = "#version 300 es";
#else
	const char *glslVersion = "#version 330 core";
#endif
	if (!ImGui_ImplOpenGL3_Init(glslVersion)) {
		ImGui_ImplSDL2_Shutdown();
		ImGui::DestroyContext();
		return false;
	}

	gInitialized = true;
	gMenuOpen = false;
	gToasts.clear();
	return true;
}

void OverlayUI::shutdown() {
	if (!gInitialized) {
		return;
	}
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	ImGui::DestroyContext();
	gInitialized = false;
	gMenuOpen = false;
	gToasts.clear();
}

bool OverlayUI::processEvent(const SDL_Event *ev) {
	if (!gInitialized || !ev) {
		return false;
	}
	if (gMenuOpen && gCaptureMode != 0) {
		if (gCaptureMode == 1 && ev->type == SDL_KEYDOWN && !ev->key.repeat) {
			if (ev->key.keysym.sym == SDLK_ESCAPE) {
				gCaptureMode = 0;
				return true;
			}
			if (ev->key.keysym.sym != SDLK_F10) {
				gCapturedCode = (int)ev->key.keysym.scancode;
				gCapturedKind = 1;
				gCaptureCompleted = true;
				gCaptureMode = 0;
			}
			return true;
		}
		if (gCaptureMode == 2) {
			if (ev->type == SDL_KEYDOWN && !ev->key.repeat && ev->key.keysym.sym == SDLK_ESCAPE) {
				gCaptureMode = 0;
				return true;
			}
			if (ev->type == SDL_CONTROLLERBUTTONDOWN) {
				gCapturedCode = (int)ev->cbutton.button;
				gCapturedKind = 2;
				gCaptureCompleted = true;
				gCaptureMode = 0;
				return true;
			}
		}
	}
	ImGui_ImplSDL2_ProcessEvent(ev);
	return gMenuOpen;
}

void OverlayUI::setMenuOpen(bool open) {
	gMenuOpen = open;
	if (!open) {
		gCaptureMode = 0;
	}
}

void OverlayUI::toggleMenu() {
	gMenuOpen = !gMenuOpen;
	if (!gMenuOpen) {
		gCaptureMode = 0;
	}
}

bool OverlayUI::isMenuOpen() const {
	return gMenuOpen;
}

bool OverlayUI::isCapturingInput() const {
	return gMenuOpen && gCaptureMode != 0;
}

void OverlayUI::pushToast(const char *text, int kind, float durationSec) {
	if (!text || !text[0]) {
		return;
	}
	// Deduplicate rapid repeated adjustments (e.g., tapping FOV '['/']' repeatedly updates existing toast cleanly)
	if (!gToasts.empty()) {
		ActiveToast &last = gToasts.back();
		if (last.age < 1.2f && (
			(strncmp(last.text.c_str(), "Field of View:", 14) == 0 && strncmp(text, "Field of View:", 14) == 0) ||
			(strncmp(last.text.c_str(), "Quick Save Slot:", 16) == 0 && strncmp(text, "Quick Save Slot:", 16) == 0) ||
			(strncmp(last.text.c_str(), "Shading:", 8) == 0 && strncmp(text, "Shading:", 8) == 0) ||
			(strncmp(last.text.c_str(), "Atmospheric Fog:", 16) == 0 && strncmp(text, "Atmospheric Fog:", 16) == 0) ||
			(strncmp(last.text.c_str(), "Controls:", 9) == 0 && strncmp(text, "Controls:", 9) == 0)
		)) {
			last.text = text;
			last.kind = kind;
			last.age = 0.16f;
			last.duration = durationSec;
			return;
		}
	}
	if (gToasts.size() >= 4) {
		gToasts.erase(gToasts.begin());
	}
	ActiveToast t;
	t.text = text;
	t.kind = kind;
	t.age = 0.0f;
	t.duration = durationSec;
	gToasts.push_back(t);
}

void OverlayUI::render(GameStub *stub, int &saveSlot, float deltaSec, bool isFullscreen, bool *outToggleFullscreen, bool *outRequestQuit, const OverlayHostCallbacks *host) {
	if (!gInitialized) {
		return;
	}
	if (stub) {
		char toastBuf[160];
		int toastKind = kToastInfo;
		while (stub->popToast(toastBuf, sizeof(toastBuf), &toastKind)) {
			pushToast(toastBuf, toastKind);
		}
	}
	if (!gMenuOpen && gToasts.empty()) {
		return;
	}

	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplSDL2_NewFrame();
	ImGui::NewFrame();

	renderToasts(deltaSec);
	renderOptionsMenu(stub, saveSlot, isFullscreen, outToggleFullscreen, outRequestQuit, host, this);

	ImGui::Render();
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
