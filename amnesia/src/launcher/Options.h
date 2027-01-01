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

// The pages with the settings

#ifndef LAUNCHER_OPTIONS_H
#define LAUNCHER_OPTIONS_H

#include <SDL3/SDL.h>
#include <imgui.h>

#include <string>
#include <utility>
#include <vector>

enum ePage { ePage_Display, ePage_Graphics, ePage_Sound, ePage_Game, ePage_Controls, ePage_Keys, ePage_Gamepad, ePage_Advanced };

/** Text, value */
typedef std::vector<std::pair<std::string, std::string>> tChoices;

struct cQuality
{
	const char *mpName, *mpHelp;
	tChoices mvValues; // Name in the section Graphics, value
};
/** The same levels as in the files of the original launcher */
extern const std::vector<cQuality> gvQualities;
void SetQuality(const cQuality &aQuality);

extern const ImVec4 gNoteColor;
extern const ImVec4 gHeadingColor;

/** Sound devices and languages, again when the folder of the game changes */
void FillChoices();
void DrawOptionPage(ePage aPage);
void SetDefaults();
/** The settings that matter most, for the top of the window */
std::string GetSummary();

/** True while an action waits for its new button. The events do not go to the window then. */
bool IsWaitingForButton();
void HandleWaiting(const SDL_Event &aEvent);

void PushSmallFont();
void Heading(const char *apText);
void Note(const char *apText);
bool BeginRows(const char *apName);
/** The value comes next. */
void BeginRow(const char *apName, const std::string &asHelp, bool abWarning = false);
bool Switch(const char *apId, bool *apValue);

#endif // LAUNCHER_OPTIONS_H
