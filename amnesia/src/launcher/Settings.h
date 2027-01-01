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

// The settings files of the game. Entries that the launcher does not know stay in
// the files. All paths are UTF-8.

#ifndef LAUNCHER_SETTINGS_H
#define LAUNCHER_SETTINGS_H

#include <string>
#include <vector>

enum eFile
{
	/** main_settings.cfg, the same for all profiles */
	eFile_Main,
	/** user_settings.cfg of the chosen profile */
	eFile_User,
	/** user_keys.cfg of the chosen profile */
	eFile_Keys
};

/** With a slash at the end */
extern std::string gsGameDir;
/** The launcher and the game are here, also with a slash */
extern std::string gsProgramDir;
/** The last result for the bottom of the window */
extern std::string gsStatus;

bool FileExists(const std::string &asPath);
bool FolderExists(const std::string &asPath);

/** Loads everything for the game in gsGameDir. */
void LoadSettings();
bool SaveSettings();
bool HasChanges();

/** The game makes the profiles, there are none before its first start. */
const std::vector<std::string>& GetProfiles();
/** -1 without profiles */
int GetProfile();
void SetProfile(int alProfile);

std::string Get(eFile aFile, const std::string &asSection, const std::string &asName, const std::string &asDefault);
void Set(eFile aFile, const std::string &asSection, const std::string &asName, const std::string &asValue);
bool GetBool(eFile aFile, const std::string &asSection, const std::string &asName, bool abDefault);

/** The value in the default files of the game */
std::string GetShipped(eFile aFile, const std::string &asSection, const std::string &asName, const std::string &asDefault);

/** An entry of config/main_init.cfg */
std::string GetInit(const char *apSection, const char *apName, const char *apDefault);

#endif // LAUNCHER_SETTINGS_H
