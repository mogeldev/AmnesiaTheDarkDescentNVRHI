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

// A window for the settings of the game. It edits the same files as the game and
// starts it. Without the data of the game next to it, it shows the first setup.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_syswm.h>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>
#include <imgui_stdlib.h>

#include "Options.h"
#include "Settings.h"
#include "Setup.h"

#include <algorithm>
#include <cfloat>
#include <filesystem>

static const char *gpTitle = "Amnesia: The Dark Descent";
static const char *gpJustine = "ptest";

static SDL_Window *gpWindow = nullptr;

//////////////////////////////////////////////////////////////////////////
// WINDOW
//////////////////////////////////////////////////////////////////////////

static void SetStyle(float afScale)
{
	ImGui::StyleColorsDark();
	ImGuiStyle &style = ImGui::GetStyle();
	style.FontSizeBase = 17.0f;
	style.FrameRounding = style.GrabRounding = style.PopupRounding = 4.0f;
	style.ChildRounding = style.WindowRounding = 6.0f;
	style.FramePadding = ImVec2(10, 5);
	style.ItemSpacing = ImVec2(10, 7);
	style.CellPadding = ImVec2(6, 7);
	style.WindowPadding = ImVec2(18, 14);
	style.ScrollbarSize = 11.0f;
	style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
	style.Colors[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
	style.Colors[ImGuiCol_ChildBg] = ImVec4(0.06f, 0.04f, 0.03f, 0.74f);
	style.Colors[ImGuiCol_PopupBg] = ImVec4(0.10f, 0.07f, 0.05f, 0.98f);
	style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
	style.Colors[ImGuiCol_Text] = ImVec4(0.96f, 0.94f, 0.90f, 1.0f);
	style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.69f, 0.64f, 0.58f, 1.0f);
	style.Colors[ImGuiCol_Border] = ImVec4(0.72f, 0.56f, 0.38f, 0.24f);
	style.Colors[ImGuiCol_TableBorderLight] = ImVec4(0.72f, 0.56f, 0.38f, 0.14f);
	style.Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.6f);
	style.Colors[ImGuiCol_NavCursor] = gHeadingColor;
	const ImVec4 accent(0.50f, 0.32f, 0.16f, 1.0f), bright(0.68f, 0.45f, 0.23f, 1.0f), dark(0.21f, 0.15f, 0.10f, 0.9f);
	for(ImGuiCol color : {ImGuiCol_Button, ImGuiCol_FrameBg, ImGuiCol_Header}) style.Colors[color] = dark;
	for(ImGuiCol color : {ImGuiCol_ButtonHovered, ImGuiCol_FrameBgHovered, ImGuiCol_HeaderHovered, ImGuiCol_TitleBgActive}) style.Colors[color] = accent;
	for(ImGuiCol color : {ImGuiCol_ButtonActive, ImGuiCol_FrameBgActive, ImGuiCol_HeaderActive, ImGuiCol_CheckMark, ImGuiCol_PlotHistogram, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive})
		style.Colors[color] = bright;
	style.ScaleAllSizes(afScale);
	style.FontScaleDpi = afScale;
}

static SDL_Texture* LoadBackground(SDL_Renderer *apRenderer)
{
	// The picture comes from the data of the game, the launcher works without it.
	int lWidth = 0, lHeight = 0;
	std::vector<unsigned char> vPixels;
	if(!LoadPicture(gsGameDir + "graphics/general/game_loading_brennenburg.jpg", lWidth, lHeight, vPixels)) return nullptr;
	SDL_Texture *pTexture = SDL_CreateTexture(apRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, lWidth, lHeight);
	if(!pTexture) return nullptr;
	SDL_UpdateTexture(pTexture, nullptr, vPixels.data(), lWidth * 4);
	SDL_SetTextureScaleMode(pTexture, SDL_ScaleModeLinear);
	return pTexture;
}

static void DrawBackground(SDL_Texture *apBackground)
{
	if(!apBackground) return;
	// Fill the window and keep the shape of the picture.
	int lWidth = 1, lHeight = 1;
	SDL_QueryTexture(apBackground, nullptr, nullptr, &lWidth, &lHeight);
	const ImVec2 vSize = ImGui::GetIO().DisplaySize;
	const float fScale = std::max(vSize.x / lWidth, vSize.y / lHeight);
	const float fX = (vSize.x - lWidth * fScale) * 0.5f;
	ImDrawList *pList = ImGui::GetBackgroundDrawList();
	pList->AddImage((ImTextureID)(intptr_t)apBackground, ImVec2(fX, 0), ImVec2(fX + lWidth * fScale, lHeight * fScale));
	pList->AddRectFilled(ImVec2(0, 0), vSize, IM_COL32(12, 8, 5, 110));
}

// Starts a window that fills everything, with the title of the game.
static void BeginMainWindow(const char *apName)
{
	ImGui::SetNextWindowPos(ImVec2(0, 0));
	ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
	ImGui::Begin(apName, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f);
	ImGui::TextUnformatted(gpTitle);
	ImGui::PopFont();
}

static bool MainButton(const char *apName, const ImVec2 &avSize)
{
	const ImGuiStyle &style = ImGui::GetStyle();
	ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_ButtonHovered]);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, style.Colors[ImGuiCol_ButtonActive]);
	const bool bPressed = ImGui::Button(apName, avSize);
	ImGui::PopStyleColor(2);
	return bPressed;
}

//////////////////////////////////////////////////////////////////////////
// SETUP
//////////////////////////////////////////////////////////////////////////

struct cSetup
{
	bool mbActive = false;
	bool mbFinished = false; // Only the last page is left
	std::string msSource, msTarget, msSourceError, msTargetError;
	std::string msData; // Empty if there is no game in msSource
	bool mbHasSettings = false, mbLink = true;
	int mlQuality = -1; // -1 keeps the settings, also the renderer
	bool mbVulkan = false;
	std::string msError;
	cInstall mInstall;
};
static cSetup gSetup;

static void CheckSetup()
{
	gSetup.msData = FindGameData(gSetup.msSource, gSetup.msSourceError);
	gSetup.msTargetError = CheckTarget(gSetup.msTarget, gSetup.msData, gsProgramDir);
	gSetup.msError.clear();
}

static void StartSetup()
{
	gSetup.mbActive = true;
	gSetup.msSource = FindSteamGame();
	gSetup.msTarget = GetDefaultTarget();
	gSetup.mbHasSettings = HasInstalledSettings();
	gSetup.mlQuality = gSetup.mbHasSettings ? -1 : (int)gvQualities.size() - 1;
	CheckSetup();
}

static void FinishSetup()
{
	const bool bSame = IsSameFolder(gSetup.msTarget, gsProgramDir);
	gsGameDir = gsProgramDir = gSetup.msTarget + "\\";
	LoadSettings();
	FillChoices();
	if(gSetup.mlQuality >= 0)
	{
		SetQuality(gvQualities[gSetup.mlQuality]);
		Set(eFile_Main, "Graphics", "RenderBackend", gSetup.mbVulkan ? "Vulkan" : "OpenGL");
	}
	const bool bSaved = SaveSettings();
	const std::string sLinkError = gSetup.mbLink ? CreateLink(GetDesktopLink(), gsProgramDir + gpLauncherFile) : "";
	if(!bSame)
	{
		// There is a launcher in the new folder now, this one has nothing left to do.
		gSetup.msError = bSaved ? sLinkError : gsStatus;
		if(!sLinkError.empty()) gSetup.mbLink = false;
		gSetup.mbFinished = true;
		return;
	}
	if(bSaved) gsStatus = sLinkError.empty() ? "Installed." : "Installed. " + sLinkError;
	gSetup.mbActive = false;
}

// The last page of the setup. Returns false when the launcher should close.
static bool DrawSetupEnd(bool abClose)
{
	const ImGuiStyle &style = ImGui::GetStyle();
	const ImVec2 vSize = ImGui::GetIO().DisplaySize;
	const float fHeight = ImGui::GetFrameHeight() * 1.3f, fWidth = ImGui::GetFontSize() * 7.5f;
	BeginMainWindow("Setup");
	ImGui::TextDisabled("Initial setup");

	if(ImGui::BeginChild("end", ImVec2(0, vSize.y - ImGui::GetCursorPosY() - fHeight - style.WindowPadding.y * 2), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
	{
		const auto Gap = [] { ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.6f)); };
		ImGui::PushFont(nullptr, style.FontSizeBase * 1.4f);
		ImGui::TextColored(gHeadingColor, "The game is installed");
		ImGui::PopFont();
		Gap();
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextUnformatted(gSetup.mbLink ? "To play, use the new shortcut on your desktop, or start Launcher.exe in this folder:" : "To play, start Launcher.exe in this folder:");
		ImGui::TextColored(gHeadingColor, "%s", gSetup.msTarget.c_str());
		Gap();
		ImGui::TextUnformatted("You do not need this launcher here any more.");
		if(!gSetup.msError.empty())
		{
			Gap();
			ImGui::TextColored(gNoteColor, "%s", gSetup.msError.c_str());
		}
		ImGui::PopTextWrapPos();
	}
	ImGui::EndChild();

	ImGui::SetCursorPos(ImVec2(vSize.x - fWidth - style.WindowPadding.x, vSize.y - fHeight - style.WindowPadding.y));
	const bool bClose = MainButton("Close", ImVec2(fWidth, fHeight));
	ImGui::End();
	return !abClose && !bClose;
}

// The name and a smaller text in the second column. An error takes the place of the text.
static void SetupText(const char *apName, const std::string &asHelp, const std::string &asError = "")
{
	ImGui::TableNextColumn();
	ImGui::TextUnformatted(apName);
	PushSmallFont();
	ImGui::PushStyleColor(ImGuiCol_Text, asError.empty() ? ImGui::GetStyle().Colors[ImGuiCol_TextDisabled] : gNoteColor);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(asError.empty() ? asHelp.c_str() : asError.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
	ImGui::PopFont();
}

static void SetupFolder(const char *apId, std::string &asFolder, bool abTarget)
{
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::PushID(apId);
	const float fButton = ImGui::GetFontSize() * 5.5f, fSpace = ImGui::GetStyle().ItemInnerSpacing.x;
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - fButton - fSpace);
	if(ImGui::InputText("##folder", &asFolder)) CheckSetup();
	ImGui::SameLine(0, fSpace);
	if(ImGui::Button("Browse", ImVec2(fButton, 0)))
	{
		SDL_SysWMinfo info;
		SDL_VERSION(&info.version);
		const std::string sPicked = PickFolder(SDL_GetWindowWMInfo(gpWindow, &info) ? info.info.win.window : nullptr, asFolder);
		if(!sPicked.empty())
		{
			asFolder = abTarget ? GetTargetIn(sPicked, gsProgramDir) : sPicked;
			CheckSetup();
		}
	}
	ImGui::PopID();
}

// Draws the first setup. Returns false when the launcher should close.
static bool DrawSetup(bool abClose)
{
	std::string sError;
	if(gSetup.mInstall.TakeResult(sError))
	{
		if(sError.empty()) FinishSetup();
		else gSetup.msError = sError;
	}
	if(gSetup.mbFinished) return DrawSetupEnd(abClose);

	const bool bRunning = gSetup.mInstall.IsRunning();
	const ImGuiStyle &style = ImGui::GetStyle();
	const ImVec2 vSize = ImGui::GetIO().DisplaySize;
	const float fHeight = ImGui::GetFrameHeight() * 1.3f, fWidth = ImGui::GetFontSize() * 7.5f;
	BeginMainWindow("Setup");
	ImGui::TextDisabled("Initial setup");

	if(ImGui::BeginChild("fields", ImVec2(0, vSize.y - ImGui::GetCursorPosY() - fHeight - style.WindowPadding.y * 2), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened))
	{
		ImGui::BeginDisabled(bRunning);
		ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(style.CellPadding.x * 2, style.CellPadding.x * 2.5f));
		if(ImGui::BeginTable("setup", 2, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp))
		{
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 1.15f);
			ImGui::TableSetupColumn("Text", ImGuiTableColumnFlags_WidthStretch, 1.0f);

			SetupFolder("source", gSetup.msSource, false);
			SetupText("Original game", "The folder of Amnesia: The Dark Descent from Steam, GOG or a disc.", gSetup.msSourceError);

			SetupFolder("target", gSetup.msTarget, true);
			SetupText("Install to", "The new game goes here and needs about 2.5 GB. The original game stays as it is, and both have their own saved games and settings.", gSetup.msTargetError);

			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-FLT_MIN);
			const char *pKeep = "Keep my settings";
			if(ImGui::BeginCombo("##quality", gSetup.mlQuality < 0 ? pKeep : gvQualities[gSetup.mlQuality].mpName))
			{
				if(gSetup.mbHasSettings && ImGui::Selectable(pKeep, gSetup.mlQuality < 0)) gSetup.mlQuality = -1;
				for(int i = 0; i < (int)gvQualities.size(); ++i)
					if(ImGui::Selectable(gvQualities[i].mpName, i == gSetup.mlQuality)) gSetup.mlQuality = i;
				ImGui::EndCombo();
			}
			const bool bKeep = gSetup.mlQuality < 0;
			SetupText("Graphics", std::string(bKeep ? "From the version that you already have." : gvQualities[gSetup.mlQuality].mpHelp) + " You can change everything later.");

			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::BeginDisabled(bKeep);
			if(ImGui::BeginCombo("##renderer", bKeep ? pKeep : gSetup.mbVulkan ? "Vulkan" : "OpenGL"))
			{
				if(ImGui::Selectable("OpenGL", !gSetup.mbVulkan)) gSetup.mbVulkan = false;
				if(ImGui::Selectable("Vulkan", gSetup.mbVulkan)) gSetup.mbVulkan = true;
				ImGui::EndCombo();
			}
			ImGui::EndDisabled();
			SetupText("Renderer", bKeep ? "From your settings." : "Both show the same picture. Vulkan is newer and needs a graphics card with Vulkan 1.3.");

			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			Switch("##link", &gSetup.mbLink);
			SetupText("Desktop shortcut", "Opens the launcher.");
			ImGui::EndTable();
		}
		ImGui::PopStyleVar();
		ImGui::EndDisabled();
	}
	ImGui::EndChild();

	const float fBottom = vSize.y - fHeight - style.WindowPadding.y, fRight = vSize.x - fWidth - style.WindowPadding.x;
	const float fEnd = fRight - style.ItemSpacing.x * 1.5f;
	ImGui::SetCursorPosY(fBottom);
	if(bRunning)
	{
		const float fProgress = gSetup.mInstall.GetProgress();
		ImGui::ProgressBar(fProgress, ImVec2(fEnd - style.WindowPadding.x, fHeight), ("Copying the game: " + std::to_string((int)(fProgress * 100.0f)) + "%").c_str());
	}
	else if(!gSetup.msError.empty())
	{
		ImGui::SetCursorPosY(fBottom + (fHeight - ImGui::CalcTextSize(gSetup.msError.c_str(), nullptr, false, fEnd - style.WindowPadding.x).y) * 0.5f);
		ImGui::PushTextWrapPos(fEnd);
		ImGui::TextColored(gNoteColor, "%s", gSetup.msError.c_str());
		ImGui::PopTextWrapPos();
	}
	ImGui::SetCursorPos(ImVec2(fRight, fBottom));
	if(bRunning)
	{
		if(ImGui::Button("Cancel", ImVec2(fWidth, fHeight))) gSetup.mInstall.Cancel();
	}
	else
	{
		ImGui::BeginDisabled(gSetup.msData.empty() || !gSetup.msTargetError.empty());
		if(MainButton("Install", ImVec2(fWidth, fHeight)))
		{
			// The folders may have changed since the last check.
			CheckSetup();
			if(!gSetup.msData.empty() && gSetup.msTargetError.empty()) gSetup.mInstall.Start(gSetup.msData, gsProgramDir, gSetup.msTarget);
		}
		ImGui::EndDisabled();
	}
	ImGui::End();

	if(abClose) gSetup.mInstall.Cancel();
	return !abClose;
}

//////////////////////////////////////////////////////////////////////////
// SETTINGS
//////////////////////////////////////////////////////////////////////////

// The first pages have the same order as ePage.
static const char *gvPages[] = {"Display", "Graphics", "Sound", "Game", "Controls", "Keys", "Gamepad", "Advanced", "Extras"};
static int glPage = 0;

// True if the launcher can close.
static bool StartGame(const char *apArguments)
{
	if(!SaveSettings()) return false;
	const std::string sError = StartProgram(gsProgramDir + gpGameFile, apArguments, gsGameDir);
	if(sError.empty()) return true;
	gsStatus = sError;
	return false;
}

// Returns true when the launcher should close.
static bool DrawExtras()
{
	bool bStarted = false;
	if(!BeginRows("extras")) return false;
	BeginRow("Justine", "The second, shorter story of the game.");
	if(ImGui::Button("Play Justine", ImVec2(-FLT_MIN, 0))) bStarted = StartGame(gpJustine);

	const std::string sStories = gsGameDir + "Remember - Short Story Collection.pdf";
	if(FileExists(sStories))
	{
		BeginRow("Remember", "Short stories from the world of the game, as a PDF.");
		if(ImGui::Button("Open", ImVec2(-FLT_MIN, 0)))
			ShellExecuteW(nullptr, L"open", std::filesystem::u8path(sStories).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}
	ImGui::EndTable();
	return bStarted;
}

static void DrawPageList()
{
	ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, ImGui::GetFontSize() * 0.15f));
	for(int i = 0; i < (int)SDL_arraysize(gvPages); ++i)
	{
		const bool bSelected = i == glPage;
		const ImVec2 vPos = ImGui::GetCursorScreenPos();
		const float fHeight = ImGui::GetFrameHeight() * 1.12f;
		ImGui::PushStyleColor(ImGuiCol_Button, bSelected ? ImGui::GetStyle().Colors[ImGuiCol_ButtonHovered] : ImVec4(0, 0, 0, 0));
		if(ImGui::Button(gvPages[i], ImVec2(-FLT_MIN, fHeight))) glPage = i;
		ImGui::PopStyleColor();
		if(bSelected)
			ImGui::GetWindowDrawList()->AddRectFilled(vPos, ImVec2(vPos.x + ImGui::GetFontSize() * 0.2f, vPos.y + fHeight), ImGui::GetColorU32(gHeadingColor), 2.0f);
	}
	ImGui::PopStyleVar(2);
}

// Draws the whole window. Returns false when the launcher should close.
static bool DrawWindow(bool abClose)
{
	const ImVec2 vSize = ImGui::GetIO().DisplaySize;
	bool bRun = true;
	BeginMainWindow("Launcher");

	const ImGuiStyle &style = ImGui::GetStyle();
	const std::string sSummary = GetSummary();
	const float fSummary = ImGui::CalcTextSize(sSummary.c_str()).x;
	if(fSummary < vSize.x - style.WindowPadding.x * 2 - ImGui::GetItemRectSize().x - ImGui::GetFontSize())
	{
		// On the same height as the lower part of the title
		const float fLine = ImGui::GetItemRectMax().y - ImGui::GetTextLineHeight() * 1.25f;
		ImGui::SameLine(vSize.x - style.WindowPadding.x - fSummary);
		ImGui::SetCursorPosY(fLine);
		ImGui::TextDisabled("%s", sSummary.c_str());
	}

	const float fHeight = ImGui::GetFrameHeight() * 1.3f, fWidth = ImGui::GetFontSize() * 7.5f;
	const float fTop = ImGui::GetCursorPosY(), fPages = vSize.y - fTop - fHeight - style.WindowPadding.y * 2;
	const ImGuiChildFlags flags = ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.WindowPadding.x * 0.5f, style.WindowPadding.x * 0.5f));
	if(ImGui::BeginChild("pages", ImVec2(ImGui::GetFontSize() * 9, fPages), flags)) DrawPageList();
	ImGui::EndChild();
	ImGui::PopStyleVar();
	ImGui::SameLine();
	// Every page has its own name, so it keeps its place when it is scrolled.
	if(ImGui::BeginChild(gvPages[glPage], ImVec2(0, fPages), flags))
	{
		if(glPage <= ePage_Advanced) DrawOptionPage((ePage)glPage);
		else if(DrawExtras()) bRun = false;
	}
	ImGui::EndChild();

	const float fBottom = vSize.y - fHeight - style.WindowPadding.y;
	ImGui::SetCursorPosY(fBottom);
	if(ImGui::Button("Defaults", ImVec2(fWidth, fHeight))) SetDefaults();

	const bool bChanged = HasChanges();
	const std::string sText = !gsStatus.empty() ? gsStatus : bChanged ? "Changes are not saved yet." : "";
	const float fRight = vSize.x - fWidth * 2 - style.ItemSpacing.x - style.WindowPadding.x;
	if(!sText.empty())
	{
		const float fLeft = style.WindowPadding.x + fWidth + style.ItemSpacing.x * 1.5f, fEnd = fRight - style.ItemSpacing.x * 1.5f;
		ImGui::SameLine(fLeft);
		ImGui::SetCursorPosY(fBottom + (fHeight - ImGui::CalcTextSize(sText.c_str(), nullptr, false, fEnd - fLeft).y) * 0.5f);
		ImGui::PushTextWrapPos(fEnd);
		ImGui::TextUnformatted(sText.c_str());
		ImGui::PopTextWrapPos();
	}

	ImGui::SetCursorPos(ImVec2(fRight, fBottom));
	if(ImGui::Button("Save", ImVec2(fWidth, fHeight))) SaveSettings();
	ImGui::SameLine();
	if(MainButton("Play", ImVec2(fWidth, fHeight)) && StartGame("")) bRun = false;

	const char *pQuestion = "Save the changes?";
	if(abClose)
	{
		if(bChanged) ImGui::OpenPopup(pQuestion);
		else bRun = false;
	}
	ImGui::SetNextWindowPos(ImVec2(vSize.x * 0.5f, vSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	if(ImGui::BeginPopupModal(pQuestion, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		if(ImGui::Button("Save", ImVec2(fWidth, 0)))
		{
			if(SaveSettings()) bRun = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if(ImGui::Button("Discard", ImVec2(fWidth, 0))) bRun = false;
		ImGui::SameLine();
		if(ImGui::Button("Cancel", ImVec2(fWidth, 0))) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::End();
	return bRun;
}

//////////////////////////////////////////////////////////////////////////
// MAIN
//////////////////////////////////////////////////////////////////////////

static std::string GetProgramDir()
{
	wchar_t vPath[32768];
	const DWORD lLength = GetModuleFileNameW(nullptr, vPath, (DWORD)SDL_arraysize(vPath));
	return std::filesystem::path(vPath, vPath + lLength).parent_path().u8string() + "\\";
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
	SDL_SetMainReady();
	SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
	if(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, gpTitle, SDL_GetError(), nullptr);
		return 1;
	}

	float fDpi = 96.0f;
	if(SDL_GetDisplayDPI(0, nullptr, &fDpi, nullptr) != 0) fDpi = 96.0f;
	const float fScale = std::max(fDpi / 96.0f, 1.0f);
	gpWindow = SDL_CreateWindow("Amnesia: The Dark Descent NVRHI Launcher", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		(int)(1040 * fScale), (int)(720 * fScale), SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
	SDL_Renderer *pRenderer = gpWindow ? SDL_CreateRenderer(gpWindow, -1, SDL_RENDERER_PRESENTVSYNC) : nullptr;
	if(!pRenderer)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, gpTitle, SDL_GetError(), nullptr);
		return 1;
	}
	SDL_SetWindowMinimumSize(gpWindow, (int)(760 * fScale), (int)(480 * fScale));

	gsGameDir = gsProgramDir = GetProgramDir();
	if(!FileExists(gsGameDir + "resources.cfg") && FileExists("resources.cfg")) gsGameDir = std::filesystem::current_path().u8string() + "\\";

	ImGui::CreateContext();
	ImGui::GetIO().IniFilename = nullptr;
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	// The font of Windows is easier to read and has more letters, for example for the names of sound devices.
	const char *pWindows = SDL_getenv("WINDIR");
	const std::string sFont = std::string(pWindows ? pWindows : "") + "/Fonts/segoeui.ttf";
	if(!pWindows || !FileExists(sFont) || !ImGui::GetIO().Fonts->AddFontFromFileTTF(sFont.c_str())) ImGui::GetIO().Fonts->AddFontDefaultVector();
	SetStyle(fScale);
	ImGui_ImplSDL2_InitForSDLRenderer(gpWindow, pRenderer);
	ImGui_ImplSDLRenderer2_Init(pRenderer);

	if(FileExists(gsGameDir + "resources.cfg"))
	{
		LoadSettings();
		FillChoices();
	}
	else StartSetup();
	SDL_Texture *pBackground = LoadBackground(pRenderer);

	bool bRun = true;
	while(bRun)
	{
		bool bClose = false;
		SDL_Event event;
		while(SDL_PollEvent(&event))
		{
			if(event.type == SDL_QUIT) bClose = true;
			else if(event.type == SDL_CONTROLLERDEVICEADDED) SDL_GameControllerOpen(event.cdevice.which);

			if(IsWaitingForButton()) HandleWaiting(event);
			else ImGui_ImplSDL2_ProcessEvent(&event);
		}
		if(SDL_GetWindowFlags(gpWindow) & SDL_WINDOW_MINIMIZED)
		{
			SDL_Delay(50);
			if(!bClose) continue;
		}

		ImGui_ImplSDLRenderer2_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		ImGui::NewFrame();
		DrawBackground(pBackground);
		if(gSetup.mbActive)
		{
			bRun = DrawSetup(bClose);
			if(!gSetup.mbActive && !pBackground) pBackground = LoadBackground(pRenderer);
		}
		else bRun = DrawWindow(bClose);
		ImGui::Render();
		SDL_SetRenderDrawColor(pRenderer, 20, 14, 10, 255);
		SDL_RenderClear(pRenderer);
		ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), pRenderer);
		SDL_RenderPresent(pRenderer);
	}

	ImGui_ImplSDLRenderer2_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	ImGui::DestroyContext();
	SDL_Quit();
	return 0;
}
