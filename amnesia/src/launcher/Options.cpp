/*
 * This file is part of Amnesia: The Dark Descent.
 *
 * Amnesia: The Dark Descent is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Amnesia: The Dark Descent is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Amnesia: The Dark Descent.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "Options.h"

#include "Settings.h"

#include <AL/al.h>
#include <AL/alc.h>

#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;

const ImVec4 gNoteColor(1.0f, 0.72f, 0.35f, 1.0f);
const ImVec4 gHeadingColor(0.90f, 0.70f, 0.42f, 1.0f);

//////////////////////////////////////////////////////////////////////////
// OPTIONS
//////////////////////////////////////////////////////////////////////////

enum eOption { eOption_Bool, eOption_Int, eOption_Float, eOption_Choice };

struct cOption
{
	ePage mPage;
	const char *mpLabel;
	eFile mFile;
	const char *mpSection, *mpName;
	eOption mType;
	const char *mpDefault; // What the game uses without an entry
	const char *mpHelp;
	float mfMin = 0, mfMax = 0;
	tChoices mvChoices;
	bool (*mpEnabled)() = nullptr;
};

static bool IsText(const std::string &asA, const char *apB) { return SDL_strcasecmp(asA.c_str(), apB) == 0; }
static bool UseVulkan() { return IsText(Get(eFile_Main, "Graphics", "RenderBackend", "OpenGL"), "vulkan"); }
static bool UseShadows() { return GetBool(eFile_Main, "Graphics", "ShadowsActive", true); }
static bool UseSSAO() { return GetBool(eFile_Main, "Graphics", "SSAOActive", true); }
static bool UseSubtitles() { return GetBool(eFile_User, "Game", "ShowSubtitles", true); }

static const tChoices gvLevels = {{"Low", "0"}, {"Medium", "1"}, {"High", "2"}};

static std::vector<cOption> gvOptions = {
	{ePage_Display, "VSync", eFile_Main, "Screen", "Vsync", eOption_Bool, "false", "No tearing, but the frame rate is limited to the one of the screen."},
	{ePage_Display, "Adaptive VSync", eFile_Main, "Screen", "AdaptiveVsync", eOption_Bool, "false", "No VSync while the frame rate is too low for it. Only with OpenGL.", 0, 0, {},
		[] { return !UseVulkan() && GetBool(eFile_Main, "Screen", "Vsync", false); }},
	{ePage_Display, "Limit frame rate", eFile_Main, "Engine", "LimitFPS", eOption_Bool, "false", "To 60 frames per second, as often as the game moves things."},
	{ePage_Display, "Brightness", eFile_Main, "Graphics", "Gamma", eOption_Float, "1.000000", "", 0.3f, 2.0f},

	{ePage_Graphics, "Renderer", eFile_Main, "Graphics", "RenderBackend", eOption_Choice, "OpenGL",
		"Both show the same picture. Vulkan needs a graphics card with Vulkan 1.3, without one the game uses OpenGL.", 0, 0, {{"OpenGL", "OpenGL"}, {"Vulkan", "Vulkan"}}},
	{ePage_Graphics, "Texture quality", eFile_Main, "Graphics", "TextureQuality", eOption_Choice, "0", "", 0, 0, {{"High", "0"}, {"Medium", "1"}, {"Low", "2"}}},
	{ePage_Graphics, "Texture filter", eFile_Main, "Graphics", "TextureFilter", eOption_Choice, "1", "", 0, 0, {{"Nearest", "0"}, {"Bilinear", "1"}, {"Trilinear", "2"}}},
	{ePage_Graphics, "Anisotropic filter", eFile_Main, "Graphics", "TextureAnisotropy", eOption_Choice, "1.000000", "Makes textures sharper that are seen from the side.", 0, 0,
		{{"Off", "0"}, {"2x", "2"}, {"4x", "4"}, {"8x", "8"}, {"16x", "16"}}},
	{ePage_Graphics, "Parallax", eFile_Main, "Graphics", "ParallaxEnabled", eOption_Bool, "true", "Gives walls and floors more depth."},
	{ePage_Graphics, "Smooth edges", eFile_Main, "Graphics", "EdgeSmooth", eOption_Bool, "false", ""},
	{ePage_Graphics, "Shadows", eFile_Main, "Graphics", "ShadowsActive", eOption_Bool, "true", ""},
	{ePage_Graphics, "Shadow quality", eFile_Main, "Graphics", "ShadowQuality", eOption_Choice, "1", "How soft the edges of shadows are.", 0, 0, gvLevels, UseShadows},
	{ePage_Graphics, "Shadow resolution", eFile_Main, "Graphics", "ShadowResolution", eOption_Choice, "2", "", 0, 0, gvLevels, UseShadows},
	{ePage_Graphics, "SSAO", eFile_Main, "Graphics", "SSAOActive", eOption_Bool, "true", "Darker corners and gaps."},
	{ePage_Graphics, "SSAO samples", eFile_Main, "Graphics", "SSAOSamples", eOption_Choice, "8", "", 0, 0, {{"4", "4"}, {"8", "8"}, {"16", "16"}, {"32", "32"}}, UseSSAO},
	{ePage_Graphics, "SSAO resolution", eFile_Main, "Graphics", "SSAOResolution", eOption_Choice, "0", "", 0, 0, {{"Medium", "0"}, {"High", "1"}}, UseSSAO},
	{ePage_Graphics, "Reflections on water", eFile_Main, "Graphics", "WorldReflection", eOption_Bool, "true", ""},
	{ePage_Graphics, "Refractions", eFile_Main, "Graphics", "Refraction", eOption_Bool, "true", "Water and glass bend the view."},
	{ePage_Graphics, "Bloom", eFile_Main, "Graphics", "PostEffectBloom", eOption_Bool, "true", "Bright things glow."},
	{ePage_Graphics, "Image trail", eFile_Main, "Graphics", "PostEffectImageTrail", eOption_Bool, "true", ""},
	{ePage_Graphics, "Sepia", eFile_Main, "Graphics", "PostEffectSepia", eOption_Bool, "true", ""},
	{ePage_Graphics, "Radial blur", eFile_Main, "Graphics", "PostEffectRadialBlur", eOption_Bool, "true", ""},
	{ePage_Graphics, "Insanity", eFile_Main, "Graphics", "PostEffectInsanity", eOption_Bool, "true", "Bends the view when the sanity is low."},

	{ePage_Sound, "Volume", eFile_Main, "Sound", "Volume", eOption_Float, "1.000000", "", 0.0f, 1.0f},
	{ePage_Sound, "Sound device", eFile_Main, "Sound", "Device", eOption_Choice, "-1", "The game keeps the number of the device. Choose it again if you connect other devices."}, // Filled in FillChoices

	{ePage_Game, "Subtitles", eFile_User, "Game", "ShowSubtitles", eOption_Bool, "true", ""},
	{ePage_Game, "Subtitles for sounds", eFile_User, "Game", "ShowEffectSubtitles", eOption_Bool, "false", "", 0, 0, {}, UseSubtitles},
	{ePage_Game, "Hints", eFile_User, "Game", "ShowHints", eOption_Bool, "true", ""},
	{ePage_Game, "Hints after death", eFile_User, "Game", "ShowDeathHints", eOption_Bool, "true", ""},
	{ePage_Game, "Crosshair", eFile_User, "Game", "ShowCrossHair", eOption_Bool, "true", ""},
	{ePage_Game, "Icons on objects", eFile_User, "Game", "FocusIconStyle", eOption_Choice, "Default", "", 0, 0, {{"Default", "Default"}, {"Simple", "Simple"}}},
	{ePage_Game, "Commentary", eFile_User, "Game", "ShowCommentary", eOption_Bool, "false", "The developers talk about the game at marked places."},
	{ePage_Game, "Quick save", eFile_User, "Debug", "AllowQuickSave", eOption_Bool, "false", "Save with F4 and load with F5."},
	{ePage_Game, "Show frame rate", eFile_User, "Debug", "ShowFPS", eOption_Bool, "true", ""},

	{ePage_Controls, "Mouse sensitivity", eFile_User, "Input", "MouseSensitivity", eOption_Float, "1.000000", "", 0.2f, 5.0f},
	{ePage_Controls, "Invert mouse", eFile_User, "Input", "InvertMouse", eOption_Bool, "false", ""},
	{ePage_Controls, "Smooth mouse", eFile_User, "Input", "SmoothMouse", eOption_Bool, "true", "Turn it off if the view feels slow to follow."},
	{ePage_Controls, "Gamepad sensitivity", eFile_User, "Input", "GamepadLookSensitivity", eOption_Float, "1.500000", "", 0.5f, 3.0f},
	{ePage_Controls, "Invert gamepad", eFile_User, "Input", "InvertGamepadLook", eOption_Bool, "false", ""},

	{ePage_Advanced, "Show start screens", eFile_Main, "Main", "ShowPreMenu", eOption_Bool, "true", "The logos before the menu."},
	{ePage_Advanced, "Pause in the background", eFile_Main, "Engine", "SleepWhenOutOfFocus", eOption_Bool, "true", "The game waits while you use another program."},
	{ePage_Advanced, "Screenshots", eFile_Main, "Main", "ScreenShotExt", eOption_Choice, "jpg", "F8 makes one, in the folder of the game.", 0, 0, {{"JPG", "jpg"}, {"PNG", "png"}, {"BMP", "bmp"}}},
	{ePage_Advanced, "Sound channels", eFile_Main, "Sound", "MaxChannels", eOption_Int, "32", "", 8, 128},
	{ePage_Advanced, "Sound buffers", eFile_Main, "Sound", "StreamBuffers", eOption_Int, "4", "For music and other long sounds.", 2, 16},
	{ePage_Advanced, "Debug menu", eFile_Main, "Main", "LoadDebugMenu", eOption_Bool, "false", "F1 opens it in a level, F2 loads the level again and F3 makes the game faster."},
	{ePage_Advanced, "Show errors", eFile_User, "Debug", "ShowErrorsAndWarnings", eOption_Bool, "false", ""},
	{ePage_Advanced, "Show sounds", eFile_User, "Debug", "ShowSoundPlaying", eOption_Bool, "true", ""},
};

// Headings above the first option of a group
static const struct { const char *mpName, *mpText; } gvHeadings[] = {
	{"TextureQuality", "Textures"}, {"ShadowsActive", "Shadows"}, {"WorldReflection", "Water and glass"}, {"PostEffectBloom", "Effects"},
	{"ShowCrossHair", "Display"}, {"AllowQuickSave", "More"},
	{"MouseSensitivity", "Mouse"}, {"GamepadLookSensitivity", "Gamepad"},
	{"MaxChannels", "Sound"}, {"LoadDebugMenu", "Tests"},
};

const std::vector<cQuality> gvQualities = {
	{"Low", "For slow graphics cards.", {{"ShadowQuality", "0"}, {"ShadowResolution", "1"}, {"WorldReflection", "false"}, {"SSAOActive", "false"}, {"SSAOResolution", "0"}, {"SSAOSamples", "8"},
		{"TextureQuality", "1"}, {"TextureFilter", "1"}, {"TextureAnisotropy", "1.000000"}, {"EdgeSmooth", "false"}, {"ParallaxEnabled", "false"}}},
	{"Medium", "Without smooth edges.", {{"ShadowQuality", "1"}, {"ShadowResolution", "2"}, {"WorldReflection", "true"}, {"SSAOActive", "true"}, {"SSAOResolution", "0"}, {"SSAOSamples", "8"},
		{"TextureQuality", "0"}, {"TextureFilter", "2"}, {"TextureAnisotropy", "1.000000"}, {"EdgeSmooth", "false"}, {"ParallaxEnabled", "true"}}},
	{"High", "Everything on, for every newer graphics card.", {{"ShadowQuality", "2"}, {"ShadowResolution", "2"}, {"WorldReflection", "true"}, {"SSAOActive", "true"}, {"SSAOResolution", "0"}, {"SSAOSamples", "16"},
		{"TextureQuality", "0"}, {"TextureFilter", "2"}, {"TextureAnisotropy", "16.000000"}, {"EdgeSmooth", "true"}, {"ParallaxEnabled", "true"}}},
};

static cOption &FindOption(const char *apName)
{
	return *std::find_if(gvOptions.begin(), gvOptions.end(), [&](const cOption &a) { return strcmp(a.mpName, apName) == 0; });
}

// Belongs to all profiles, so it is above them and not in the list.
static tChoices gvLanguages;

void FillChoices()
{
	tChoices &vDevices = FindOption("Device").mvChoices;
	vDevices = {{"Default", "-1"}};
	if(alcIsExtensionPresent(nullptr, "ALC_ENUMERATE_ALL_EXT"))
	{
		// Names one after the other, an empty one is the end. The game counts them in the same order.
		const char *pName = alcGetString(nullptr, ALC_ALL_DEVICES_SPECIFIER);
		for(int i = 0; pName && *pName; pName += strlen(pName) + 1, ++i) vDevices.push_back({pName, std::to_string(i)});
	}

	gvLanguages.clear();
	std::error_code error;
	for(const fs::directory_entry &entry : fs::directory_iterator(fs::u8path(gsGameDir + GetInit("Directories", "GameLanguageFolder", "config/lang_main/")), error))
	{
		if(entry.path().extension() != ".lang") continue;
		std::string sName = entry.path().stem().u8string();
		if(sName.empty()) continue;
		sName[0] = (char)SDL_toupper(sName[0]);
		std::replace(sName.begin(), sName.end(), '_', ' ');
		gvLanguages.push_back({sName, entry.path().filename().u8string()});
	}
	std::sort(gvLanguages.begin(), gvLanguages.end());
}

//////////////////////////////////////////////////////////////////////////
// WIDGETS
//////////////////////////////////////////////////////////////////////////

void PushSmallFont() { ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 0.87f); }

// On a wide window the values would be far away from their names.
static float GetRowWidth() { return std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 54); }

void Heading(const char *apText)
{
	if(ImGui::GetCursorPosY() > ImGui::GetStyle().WindowPadding.y + 1) ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.5f));
	ImGui::TextColored(gHeadingColor, "%s", apText);
}

void Note(const char *apText)
{
	PushSmallFont();
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + GetRowWidth());
	ImGui::TextDisabled("%s", apText);
	ImGui::PopTextWrapPos();
	ImGui::PopFont();
}

bool BeginRows(const char *apName)
{
	if(!ImGui::BeginTable(apName, 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerH, ImVec2(GetRowWidth(), 0))) return false;
	ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
	ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 14);
	return true;
}

// The name with a smaller text below it. The value is in the middle of the height and as wide as its column.
void BeginRow(const char *apName, const std::string &asHelp, bool abWarning)
{
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	const float fLine = ImGui::GetTextLineHeight(), fGap = fLine * 0.1f, fFrame = ImGui::GetFrameHeight();
	float fText = fLine;
	if(!asHelp.empty())
	{
		PushSmallFont();
		fText += fGap + ImGui::CalcTextSize(asHelp.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y;
		ImGui::PopFont();
	}
	const float fTop = ImGui::GetCursorPosY(), fRow = std::max(fText, fFrame);

	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, fGap));
	ImGui::SetCursorPosY(fTop + (fRow - fText) * 0.5f);
	ImGui::TextUnformatted(apName);
	if(!asHelp.empty())
	{
		PushSmallFont();
		ImGui::PushStyleColor(ImGuiCol_Text, abWarning ? gNoteColor : ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextUnformatted(asHelp.c_str());
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
		ImGui::PopFont();
	}
	ImGui::PopStyleVar();

	ImGui::TableNextColumn();
	ImGui::SetCursorPosY(fTop + (fRow - fFrame) * 0.5f);
	ImGui::SetNextItemWidth(-FLT_MIN);
}

// A switch at the right end of the column
bool Switch(const char *apId, bool *apValue)
{
	const float fHeight = ImGui::GetFrameHeight() * 0.76f, fWidth = fHeight * 1.9f;
	ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - fWidth,
		ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - fHeight) * 0.5f));
	const ImVec2 vPos = ImGui::GetCursorScreenPos(), vEnd(vPos.x + fWidth, vPos.y + fHeight);
	const bool bClicked = ImGui::InvisibleButton(apId, ImVec2(fWidth, fHeight), ImGuiButtonFlags_EnableNav);
	if(bClicked) *apValue = !*apValue;

	const bool bHovered = ImGui::IsItemHovered();
	const float fRadius = fHeight * 0.5f;
	ImDrawList *pList = ImGui::GetWindowDrawList();
	pList->AddRectFilled(vPos, vEnd, ImGui::GetColorU32(*apValue ? (bHovered ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered) :
		(bHovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg)), fRadius);
	pList->AddRect(vPos, vEnd, ImGui::GetColorU32(ImGuiCol_Border), fRadius);
	pList->AddCircleFilled(ImVec2(*apValue ? vEnd.x - fRadius : vPos.x + fRadius, vPos.y + fRadius), fRadius * 0.68f,
		ImGui::GetColorU32(*apValue ? ImGuiCol_Text : ImGuiCol_TextDisabled));
	if(ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
		pList->AddRect(ImVec2(vPos.x - 3, vPos.y - 3), ImVec2(vEnd.x + 3, vEnd.y + 3), ImGui::GetColorU32(ImGuiCol_NavCursor), fRadius + 3);
	return bClicked;
}

static bool ToNumber(const std::string &asText, double &afNumber)
{
	char *pEnd;
	afNumber = strtod(asText.c_str(), &pEnd);
	return !asText.empty() && !*pEnd;
}

// The text of a value, or the value itself if it is not in the list.
static std::string GetChoiceText(const tChoices &avChoices, const std::string &asValue)
{
	std::string sText = asValue;
	double fValue, fChoice;
	for(const auto &choice : avChoices)
	{
		// Between two numbers the lower one counts, an anisotropy of 1 is off.
		if(ToNumber(asValue, fValue) && ToNumber(choice.second, fChoice) ? fChoice <= fValue : IsText(choice.second, asValue.c_str()))
			sText = choice.first;
	}
	return sText;
}

static void DrawChoice(eFile aFile, const char *apSection, const char *apName, const char *apDefault, const tChoices &avChoices)
{
	const std::string sText = GetChoiceText(avChoices, Get(aFile, apSection, apName, apDefault));
	if(!ImGui::BeginCombo("##value", sText.c_str())) return;
	for(size_t i = 0; i < avChoices.size(); ++i)
	{
		// Two sound devices can have the same name.
		ImGui::PushID((int)i);
		if(ImGui::Selectable(avChoices[i].first.c_str(), avChoices[i].first == sText)) Set(aFile, apSection, apName, avChoices[i].second);
		ImGui::PopID();
	}
	ImGui::EndCombo();
}

static void DrawOption(const cOption &aOption)
{
	const std::string sValue = Get(aOption.mFile, aOption.mpSection, aOption.mpName, aOption.mpDefault);
	const auto SetValue = [&](const std::string &asValue) { Set(aOption.mFile, aOption.mpSection, aOption.mpName, asValue); };

	ImGui::PushID(aOption.mpSection);
	ImGui::PushID(aOption.mpName);
	ImGui::BeginDisabled((aOption.mFile != eFile_Main && GetProfile() < 0) || (aOption.mpEnabled && !aOption.mpEnabled()));
	BeginRow(aOption.mpLabel, aOption.mpHelp);

	switch(aOption.mType)
	{
	case eOption_Bool:
	{
		bool bValue = IsText(sValue, "true");
		if(Switch("##value", &bValue)) SetValue(bValue ? "true" : "false");
		break;
	}
	case eOption_Int:
	{
		int lValue = atoi(sValue.c_str());
		if(ImGui::SliderInt("##value", &lValue, (int)aOption.mfMin, (int)aOption.mfMax, "%d", ImGuiSliderFlags_AlwaysClamp)) SetValue(std::to_string(lValue));
		break;
	}
	case eOption_Float:
	{
		float fValue = (float)atof(sValue.c_str());
		if(ImGui::SliderFloat("##value", &fValue, aOption.mfMin, aOption.mfMax, "%.2f", ImGuiSliderFlags_AlwaysClamp)) SetValue(std::to_string(fValue));
		break;
	}
	case eOption_Choice:
		DrawChoice(aOption.mFile, aOption.mpSection, aOption.mpName, aOption.mpDefault, aOption.mvChoices);
		break;
	}

	ImGui::EndDisabled();
	ImGui::PopID();
	ImGui::PopID();
}

//////////////////////////////////////////////////////////////////////////
// SCREEN AND QUALITY
//////////////////////////////////////////////////////////////////////////

static const char *gvModes[] = {"Window", "Borderless window", "Exclusive full screen"};

static int GetNumber(const char *apName, const char *apDefault) { return atoi(Get(eFile_Main, "Screen", apName, apDefault).c_str()); }

// The game makes a borderless window in the size of the desktop if the size is 0.
static std::vector<SDL_DisplayID> GetDisplays()
{
	int lNum = 0;
	SDL_DisplayID *pDisplays = SDL_GetDisplays(&lNum);
	const std::vector<SDL_DisplayID> vDisplays(pDisplays, pDisplays + lNum);
	SDL_free(pDisplays);
	return vDisplays;
}

// The settings have the index of the screen.
static SDL_DisplayID GetDisplay()
{
	const std::vector<SDL_DisplayID> vDisplays = GetDisplays();
	const size_t lDisplay = (size_t)GetNumber("Display", "0");
	return lDisplay < vDisplays.size() ? vDisplays[lDisplay] : SDL_GetPrimaryDisplay();
}

static int GetMode()
{
	if(GetNumber("Width", "800") == 0 && GetNumber("Height", "600") == 0) return 1;
	return GetBool(eFile_Main, "Screen", "FullScreen", false) ? 2 : 0;
}

static void SetSize(int alWidth, int alHeight)
{
	Set(eFile_Main, "Screen", "Width", std::to_string(alWidth));
	Set(eFile_Main, "Screen", "Height", std::to_string(alHeight));
}

static void SetMode(int alMode)
{
	const int lOld = GetMode();
	Set(eFile_Main, "Screen", "FullScreen", alMode == 0 ? "false" : "true");
	if(alMode == 1) SetSize(0, 0);
	else if(lOld == 1)
	{
		const SDL_DisplayMode *pMode = alMode == 2 ? SDL_GetDesktopDisplayMode(GetDisplay()) : nullptr;
		if(pMode) SetSize(pMode->w, pMode->h);
		else SetSize(1280, 720);
	}
}

static void DrawScreen()
{
	const int lMode = GetMode();
	BeginRow("Display mode", "Borderless makes it easy to switch to other programs. Exclusive full screen can change the resolution of the screen.");
	if(ImGui::BeginCombo("##mode", gvModes[lMode]))
	{
		for(int i = 0; i < (int)SDL_arraysize(gvModes); ++i) if(ImGui::Selectable(gvModes[i], i == lMode)) SetMode(i);
		ImGui::EndCombo();
	}

	ImGui::BeginDisabled(lMode == 1);
	BeginRow("Resolution", lMode == 1 ? "A borderless window has the resolution of the desktop." : "");
	const std::string sNow = lMode == 1 ? "Desktop" : Get(eFile_Main, "Screen", "Width", "800") + " x " + Get(eFile_Main, "Screen", "Height", "600");
	if(ImGui::BeginCombo("##resolution", sNow.c_str()))
	{
		int lNum = 0;
		SDL_DisplayMode **pModes = SDL_GetFullscreenDisplayModes(GetDisplay(), &lNum);
		std::vector<std::pair<int, int>> vSizes;
		for(int i = 0; i < lNum; ++i) vSizes.push_back({pModes[i]->w, pModes[i]->h});
		SDL_free(pModes);
		std::sort(vSizes.rbegin(), vSizes.rend());
		vSizes.erase(std::unique(vSizes.begin(), vSizes.end()), vSizes.end());
		for(const auto &size : vSizes)
		{
			const std::string sText = std::to_string(size.first) + " x " + std::to_string(size.second);
			if(ImGui::Selectable(sText.c_str(), sText == sNow)) SetSize(size.first, size.second);
		}
		ImGui::EndCombo();
	}
	ImGui::EndDisabled();

	tChoices vDisplays;
	for(SDL_DisplayID display : GetDisplays())
	{
		const char *pName = SDL_GetDisplayName(display);
		const size_t lIndex = vDisplays.size();
		vDisplays.push_back({std::to_string(lIndex + 1) + ": " + (pName ? pName : "Screen"), std::to_string(lIndex)});
	}
	if(vDisplays.size() < 2) return;
	BeginRow("Screen", "");
	ImGui::PushID("display");
	DrawChoice(eFile_Main, "Screen", "Display", "0", vDisplays);
	ImGui::PopID();
}

static bool IsQuality(const cQuality &aQuality)
{
	for(const auto &value : aQuality.mvValues)
	{
		const std::string sNow = Get(eFile_Main, "Graphics", value.first, FindOption(value.first.c_str()).mpDefault);
		double fNow, fWanted;
		if(ToNumber(sNow, fNow) && ToNumber(value.second, fWanted) ? std::max(fNow, 1.0) != std::max(fWanted, 1.0) || (fNow != fWanted && value.first != "TextureAnisotropy")
			: !IsText(sNow, value.second.c_str())) return false;
	}
	return true;
}

void SetQuality(const cQuality &aQuality)
{
	for(const auto &value : aQuality.mvValues) Set(eFile_Main, "Graphics", value.first, value.second);
}

static const char* GetQualityName()
{
	for(const cQuality &quality : gvQualities) if(IsQuality(quality)) return quality.mpName;
	return "Custom";
}

static void DrawQuality()
{
	const char *pNow = GetQualityName();
	BeginRow("Quality", "Chooses textures, shadows, SSAO, reflections and smooth edges below.");
	if(!ImGui::BeginCombo("##quality", pNow)) return;
	for(const cQuality &quality : gvQualities) if(ImGui::Selectable(quality.mpName, pNow == quality.mpName)) SetQuality(quality);
	ImGui::EndCombo();
}

std::string GetSummary()
{
	const int lMode = GetMode();
	return (lMode == 1 ? std::string("Desktop") : Get(eFile_Main, "Screen", "Width", "800") + " x " + Get(eFile_Main, "Screen", "Height", "600"))
		+ "   |   " + (UseVulkan() ? "Vulkan" : "OpenGL") + "   |   " + GetQualityName();
}

//////////////////////////////////////////////////////////////////////////
// BUTTONS
//////////////////////////////////////////////////////////////////////////

struct cAction
{
	const char *mpName, *mpLabel;
	const char *mpDefault; // What the game uses if both entries are empty
};

static const cAction gvActions[] = {
	{"Forward", "Forward", "Keyboard.W"}, {"Backward", "Backward", "Keyboard.S"}, {"Left", "Left", "Keyboard.A"}, {"Right", "Right", "Keyboard.D"},
	{"Run", "Run", "Keyboard.LeftShift"}, {"Crouch", "Crouch", "Keyboard.LeftControl"}, {"Jump", "Jump", "Keyboard.Space"},
	{"LeanLeft", "Lean left", "Keyboard.Q"}, {"LeanRight", "Lean right", "Keyboard.E"}, {"Lean", "Lean and move", "Keyboard.LeftAlt"},
	{"Interact", "Interact", "MouseButton.LeftMouse"}, {"Attack", "Throw or attack", "MouseButton.RightMouse"}, {"Rotate", "Rotate object", "Keyboard.R"},
	{"Lantern", "Lantern", "Keyboard.F"}, {"Inventory", "Inventory", "Keyboard.Tab"}, {"Journal", "Journal", "Keyboard.J"},
	{"QuestLog", "Mementos", "Keyboard.M"}, {"RecentText", "Recent text", "Keyboard.N"}, {"CrosshairToggle", "Crosshair on or off", "Keyboard.X"},
};

// Names of the keys that are not letters, digits or F keys, see cKeyboardSDL::SDLToKey and iKeyboard::KeyToString.
static const struct { int mlKey; const char *mpName, *mpText; } gvKeyNames[] = {
	{SDLK_BACKSPACE, "BackSpace", "Backspace"}, {SDLK_TAB, "Tab", "Tab"}, {SDLK_RETURN, "Return", "Return"}, {SDLK_PAUSE, "Pause", "Pause"}, {SDLK_SPACE, "Space", "Space"},
	{SDLK_EXCLAIM, "Exclaim", "!"}, {SDLK_DBLAPOSTROPHE, "DblQoute", "\""}, {SDLK_HASH, "Hash", "#"}, {SDLK_DOLLAR, "Dollar", "$"}, {SDLK_AMPERSAND, "Ampersand", "&"}, {SDLK_APOSTROPHE, "Quote", "'"},
	{SDLK_LEFTPAREN, "LeftParent", "("}, {SDLK_RIGHTPAREN, "RightParent", ")"}, {SDLK_ASTERISK, "Asterisk", "*"}, {SDLK_PLUS, "Plus", "+"}, {SDLK_COMMA, "Comma", ","},
	{SDLK_MINUS, "Minus", "-"}, {SDLK_PERIOD, "Period", "."}, {SDLK_SLASH, "Slash", "/"}, {SDLK_COLON, "Colon", ":"}, {SDLK_SEMICOLON, "SemiColon", ";"}, {SDLK_LESS, "Less", "<"},
	{SDLK_EQUALS, "Equals", "="}, {SDLK_GREATER, "Greater", ">"}, {SDLK_QUESTION, "Question", "?"}, {SDLK_AT, "At", "@"}, {SDLK_LEFTBRACKET, "LeftBracket", "["},
	{SDLK_BACKSLASH, "BackSlash", "\\"}, {SDLK_GRAVE, "BackSlash", "\\"}, {SDLK_RIGHTBRACKET, "RightBracket", "]"}, {SDLK_CARET, "Caret", "^"}, {SDLK_UNDERSCORE, "Underscore", "_"},
	{SDLK_DELETE, "Delete", "Delete"}, {SDLK_INSERT, "Insert", "Insert"}, {SDLK_HOME, "Home", "Home"}, {SDLK_END, "End", "End"}, {SDLK_PAGEUP, "PageUp", "Page up"}, {SDLK_PAGEDOWN, "PageDown", "Page down"},
	{SDLK_UP, "Up", "Up"}, {SDLK_DOWN, "Down", "Down"}, {SDLK_LEFT, "Left", "Left"}, {SDLK_RIGHT, "Right", "Right"},
	{SDLK_KP_0, "KP_0", "Keypad 0"}, {SDLK_KP_1, "KP_1", "Keypad 1"}, {SDLK_KP_2, "KP_2", "Keypad 2"}, {SDLK_KP_3, "KP_3", "Keypad 3"}, {SDLK_KP_4, "KP_4", "Keypad 4"},
	{SDLK_KP_5, "KP_5", "Keypad 5"}, {SDLK_KP_6, "KP_6", "Keypad 6"}, {SDLK_KP_7, "KP_7", "Keypad 7"}, {SDLK_KP_8, "KP_8", "Keypad 8"}, {SDLK_KP_9, "KP_9", "Keypad 9"},
	{SDLK_KP_PERIOD, "KP_Period", "Keypad ."}, {SDLK_KP_DIVIDE, "KP_Divide", "Keypad /"}, {SDLK_KP_MULTIPLY, "KP_Multiply", "Keypad *"}, {SDLK_KP_MINUS, "KP_Minus", "Keypad -"},
	{SDLK_KP_PLUS, "KP_Plus", "Keypad +"}, {SDLK_KP_ENTER, "KP_Enter", "Keypad Enter"},
	{SDLK_NUMLOCKCLEAR, "NumLock", "Num lock"}, {SDLK_CAPSLOCK, "CapsLock", "Caps lock"}, {SDLK_SCROLLLOCK, "ScrollLock", "Scroll lock"},
	{SDLK_LSHIFT, "LeftShift", "Left Shift"}, {SDLK_RSHIFT, "RightShift", "Right Shift"}, {SDLK_LCTRL, "LeftControl", "Left Ctrl"}, {SDLK_RCTRL, "RightControl", "Right Ctrl"},
	{SDLK_LALT, "LeftAlt", "Left Alt"}, {SDLK_RALT, "RightAlt", "Right Alt"},
};

static const tChoices gvButtonTexts = {
	{"Left mouse button", "MouseButton.LeftMouse"}, {"Middle mouse button", "MouseButton.MiddleMouse"}, {"Right mouse button", "MouseButton.RightMouse"},
	{"Wheel up", "MouseButton.WheelUp"}, {"Wheel down", "MouseButton.WheelDown"}, {"Mouse button 4", "MouseButton.Mouse6"},
	{"Back", "GamepadButton.Button Back"}, {"Left stick", "GamepadButton.Button LeftStick"}, {"Right stick", "GamepadButton.Button RightStick"},
	{"LB", "GamepadButton.Button LeftShoulder"}, {"RB", "GamepadButton.Button RightShoulder"}, {"D-pad up", "GamepadButton.Button DpadUp"}, {"D-pad down", "GamepadButton.Button DpadDown"},
	{"D-pad left", "GamepadButton.Button DpadLeft"}, {"D-pad right", "GamepadButton.Button DpadRight"},
	{"LT", "GamepadAxis.Axis LeftTrigger.Positive"}, {"RT", "GamepadAxis.Axis RightTrigger.Positive"},
	{"Left stick up", "GamepadAxis.Axis LeftY.Negative"}, {"Left stick down", "GamepadAxis.Axis LeftY.Positive"},
	{"Left stick left", "GamepadAxis.Axis LeftX.Negative"}, {"Left stick right", "GamepadAxis.Axis LeftX.Positive"},
};

static const char *gvSlots[] = {"Primary", "Secondary"};

static const cAction *gpWaiting = nullptr;
static bool gbWaitingForGamepad = false;

static bool IsGamepad(const std::string &asInput) { return asInput.compare(0, 7, "Gamepad") == 0; }

static std::string GetInput(const cAction &aAction, int alSlot) { return Get(eFile_Keys, aAction.mpName, gvSlots[alSlot], ""); }

// The game mixes keys and gamepad buttons in its two entries. Returns -1 if there is none of this kind.
static int FindSlot(const cAction &aAction, bool abGamepad)
{
	for(int i = 0; i < 2; ++i)
	{
		const std::string sInput = GetInput(aAction, i);
		if(!sInput.empty() && IsGamepad(sInput) == abGamepad) return i;
	}
	return -1;
}

static std::string FindInput(const cAction &aAction, bool abGamepad)
{
	const int lSlot = FindSlot(aAction, abGamepad);
	if(lSlot >= 0) return GetInput(aAction, lSlot);
	return !abGamepad && GetInput(aAction, 0).empty() && GetInput(aAction, 1).empty() ? aAction.mpDefault : "";
}

static void SetInput(const cAction &aAction, bool abGamepad, const std::string &asInput)
{
	int lSlot = FindSlot(aAction, abGamepad);
	if(lSlot < 0) lSlot = GetInput(aAction, 0).empty() ? 0 : 1;
	Set(eFile_Keys, aAction.mpName, gvSlots[lSlot], asInput);
	Set(eFile_Keys, aAction.mpName, gvSlots[1 - lSlot], GetInput(aAction, 1 - lSlot));
}

static std::string GetInputText(const std::string &asInput)
{
	if(asInput.empty()) return "-";
	for(const auto &text : gvButtonTexts) if(text.second == asInput) return text.first;
	std::string sName = asInput.substr(asInput.find('.') + 1);
	if(sName.compare(0, 7, "Button ") == 0) return sName.substr(7);
	if(asInput.compare(0, 9, "Keyboard.") == 0) for(const auto &key : gvKeyNames) if(sName == key.mpName) return key.mpText;
	return sName;
}

static std::string GetKeyName(int alKey)
{
	if(alKey >= SDLK_A && alKey <= SDLK_Z) return std::string(1, (char)('A' + alKey - SDLK_A));
	if(alKey >= SDLK_0 && alKey <= SDLK_9) return std::string(1, (char)alKey);
	if(alKey >= SDLK_F1 && alKey <= SDLK_F12) return "F" + std::to_string(alKey - SDLK_F1 + 1);
	for(const auto &key : gvKeyNames) if(key.mlKey == alKey) return key.mpName;
	return "";
}

static void DrawButtons(bool abGamepad)
{
	Note(abGamepad ? "Click a button, then press the new one on the gamepad. Escape cancels."
		: "Click a button, then press the new key or mouse button. Escape cancels.");
	if(!BeginRows(abGamepad ? "gamepad" : "keys")) return;
	ImGui::BeginDisabled(GetProfile() < 0);
	for(const cAction &action : gvActions)
	{
		const std::string sInput = FindInput(action, abGamepad), sText = GetInputText(sInput);
		std::string sAlso;
		for(const cAction &other : gvActions)
			if(&other != &action && !sInput.empty() && FindInput(other, abGamepad) == sInput)
				sAlso += (sAlso.empty() ? "Also used for: " : ", ") + std::string(other.mpLabel);

		ImGui::PushID(action.mpName);
		BeginRow(action.mpLabel, sAlso, true);
		const float fClear = abGamepad ? ImGui::GetFontSize() * 4 : 0.0f, fSpace = abGamepad ? ImGui::GetStyle().ItemInnerSpacing.x : 0.0f;
		if(ImGui::Button((gpWaiting == &action ? std::string("...") : sText + "##input").c_str(), ImVec2(ImGui::GetContentRegionAvail().x - fClear - fSpace, 0)))
		{
			gpWaiting = &action;
			gbWaitingForGamepad = abGamepad;
		}
		if(abGamepad)
		{
			ImGui::SameLine(0, fSpace);
			ImGui::BeginDisabled(sInput.empty());
			if(ImGui::Button("Clear", ImVec2(fClear, 0))) SetInput(action, true, "");
			ImGui::EndDisabled();
		}
		ImGui::PopID();
	}
	ImGui::EndDisabled();
	ImGui::EndTable();
}

bool IsWaitingForButton() { return gpWaiting != nullptr; }

void HandleWaiting(const SDL_Event &aEvent)
{
	std::string sInput;
	if(aEvent.type == SDL_EVENT_KEY_DOWN)
	{
		if(aEvent.key.key == SDLK_ESCAPE) { gpWaiting = nullptr; return; }
		if(gbWaitingForGamepad) return;
		const std::string sName = GetKeyName(aEvent.key.key);
		if(sName.empty()) { gsStatus = "The game does not know this key."; return; }
		sInput = "Keyboard." + sName;
	}
	else if(aEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !gbWaitingForGamepad)
	{
		const Uint8 lButton = aEvent.button.button;
		const char *pName = lButton == SDL_BUTTON_LEFT ? "LeftMouse" : lButton == SDL_BUTTON_MIDDLE ? "MiddleMouse" : lButton == SDL_BUTTON_RIGHT ? "RightMouse"
			: lButton == SDL_BUTTON_X1 ? "Mouse6" : nullptr;
		if(pName) sInput = std::string("MouseButton.") + pName;
	}
	else if(aEvent.type == SDL_EVENT_MOUSE_WHEEL && !gbWaitingForGamepad && aEvent.wheel.integer_y != 0)
	{
		sInput = aEvent.wheel.integer_y > 0 ? "MouseButton.WheelUp" : "MouseButton.WheelDown";
	}
	else if(aEvent.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && gbWaitingForGamepad)
	{
		// The same order as in SDL. Start opens the menu and can not be changed.
		static const char *vNames[] = {"A", "B", "X", "Y", "Back", nullptr, nullptr, "LeftStick", "RightStick", "LeftShoulder", "RightShoulder", "DpadUp", "DpadDown", "DpadLeft", "DpadRight"};
		const int lButton = aEvent.gbutton.button;
		if(lButton < (int)SDL_arraysize(vNames) && vNames[lButton]) sInput = std::string("GamepadButton.Button ") + vNames[lButton];
	}
	else if(aEvent.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && gbWaitingForGamepad && abs((int)aEvent.gaxis.value) > 16000)
	{
		// The right stick moves the view.
		const int lAxis = aEvent.gaxis.axis;
		const char *pName = lAxis == SDL_GAMEPAD_AXIS_LEFTX ? "LeftX" : lAxis == SDL_GAMEPAD_AXIS_LEFTY ? "LeftY"
			: lAxis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "LeftTrigger" : lAxis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? "RightTrigger" : nullptr;
		if(pName) sInput = std::string("GamepadAxis.Axis ") + pName + (aEvent.gaxis.value > 0 ? ".Positive" : ".Negative");
	}
	if(sInput.empty()) return;
	SetInput(*gpWaiting, gbWaitingForGamepad, sInput);
	gpWaiting = nullptr;
}

//////////////////////////////////////////////////////////////////////////
// PAGES
//////////////////////////////////////////////////////////////////////////

static void DrawProfile()
{
	if(GetProfile() < 0)
	{
		ImGui::PushStyleColor(ImGuiCol_TextDisabled, gNoteColor);
		Note("These settings belong to a profile. Start the game and make one in its menu first.");
		ImGui::PopStyleColor();
		return;
	}
	if(!BeginRows("profile")) return;
	BeginRow("Profile", "The settings on this page are only for this one.");
	if(ImGui::BeginCombo("##profile", GetProfiles()[GetProfile()].c_str()))
	{
		for(int i = 0; i < (int)GetProfiles().size(); ++i) if(ImGui::Selectable(GetProfiles()[i].c_str(), i == GetProfile())) SetProfile(i);
		ImGui::EndCombo();
	}
	ImGui::EndTable();
}

void DrawOptionPage(ePage aPage)
{
	if(aPage == ePage_Game)
	{
		if(BeginRows("language"))
		{
			BeginRow("Language", "Of texts and subtitles.");
			DrawChoice(eFile_Main, "Main", "StartLanguage", "english.lang", gvLanguages);
			ImGui::EndTable();
		}
		ImGui::Spacing();
	}
	if(aPage == ePage_Game || aPage == ePage_Controls || aPage == ePage_Keys || aPage == ePage_Gamepad)
	{
		DrawProfile();
		ImGui::Spacing();
	}
	if(aPage == ePage_Keys || aPage == ePage_Gamepad) { DrawButtons(aPage == ePage_Gamepad); return; }

	bool bOpen = false;
	for(const cOption &option : gvOptions)
	{
		if(option.mPage != aPage) continue;
		for(const auto &heading : gvHeadings)
		{
			if(strcmp(heading.mpName, option.mpName) != 0) continue;
			if(bOpen) ImGui::EndTable();
			bOpen = false;
			Heading(heading.mpText);
		}
		if(!bOpen)
		{
			if(!BeginRows("options")) return;
			bOpen = true;
			if(strcmp(option.mpName, "Vsync") == 0) DrawScreen();
		}
		DrawOption(option);
		if(strcmp(option.mpName, "RenderBackend") == 0) DrawQuality();
	}
	if(bOpen) ImGui::EndTable();
}

void SetDefaults()
{
	// The default files of the game first, then the defaults in its code.
	for(const cOption &option : gvOptions) Set(option.mFile, option.mpSection, option.mpName, GetShipped(option.mFile, option.mpSection, option.mpName, option.mpDefault));
	Set(eFile_Main, "Screen", "Display", "0");
	SetMode(1);
	for(const cAction &action : gvActions) for(const char *pSlot : gvSlots) Set(eFile_Keys, action.mpName, pSlot, GetShipped(eFile_Keys, action.mpName, pSlot, ""));
	gsStatus = "Default settings, not saved yet.";
}
