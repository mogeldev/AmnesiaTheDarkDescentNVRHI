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

// The files of the first setup, without its window, and everything that needs
// Windows itself. The setup puts this program and the data of the original game
// together in a new folder. All paths are UTF-8.

#ifndef LAUNCHER_SETUP_H
#define LAUNCHER_SETUP_H

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

extern const char *gpGameFile;
extern const char *gpLauncherFile;

/** The data of the game in one of the Steam libraries, empty if there is none */
std::string FindSteamGame();
/**
 * Looks for the data of the game in a folder and in its folder "redist".
 * \return the folder with the data, or empty and the reason in asError
 */
std::string FindGameData(const std::string &asFolder, std::string &asError);

std::string GetDefaultTarget();
/** A folder with other files in it gets a new one inside. */
std::string GetTargetIn(const std::string &asFolder, const std::string &asProgram);
/** \return why the game can not go there, or empty */
std::string CheckTarget(const std::string &asTarget, const std::string &asData, const std::string &asProgram);
bool IsSameFolder(const std::string &asA, const std::string &asB);
/** Are there settings of a game that the setup made before? */
bool HasInstalledSettings();

std::string GetDocumentsFolder();
std::string GetDesktopLink();
/** \return the error, or empty */
std::string CreateLink(const std::string &asLink, const std::string &asProgram);
/** \return the error, or empty */
std::string StartProgram(const std::string &asProgram, const std::string &asArguments, const std::string &asFolder);
/** Waits for the player. \return empty if the dialog was cancelled */
std::string PickFolder(void *apWindow, const std::string &asStart);
/** \param avPixels Four bytes per pixel: red, green, blue and alpha */
bool LoadPicture(const std::string &asFile, int &alWidth, int &alHeight, std::vector<unsigned char> &avPixels);

/** Copies in a thread of its own. */
class cInstall
{
public:
	~cInstall() { Cancel(); }

	/** \param asProgram The folder of the launcher, it can also be the target. */
	void Start(const std::string &asData, const std::string &asProgram, const std::string &asTarget);
	/** Waits for the current file and removes the new ones. */
	void Cancel();

	bool IsRunning() const { return mThread.joinable() && !mbDone; }
	/** True once after the end */
	bool TakeResult(std::string &asError);
	float GetProgress() const { return mlTotal ? (float)((double)mlCopied / (double)mlTotal) : 0.0f; }

private:
	void Run(const std::string &asData, const std::string &asProgram, const std::string &asTarget);

	std::thread mThread;
	std::atomic<bool> mbCancel{false}, mbDone{false};
	std::atomic<uint64_t> mlCopied{0}, mlTotal{0};
	std::string msError;
};

#endif // LAUNCHER_SETUP_H
