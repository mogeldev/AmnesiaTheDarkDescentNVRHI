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

#include "Settings.h"

#include "Setup.h"

#include "impl/tinyXML/tinyxml.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

namespace fs = std::filesystem;

std::string gsGameDir;
std::string gsProgramDir;
std::string gsStatus;

typedef std::unique_ptr<TiXmlDocument> tDocument;

struct cSettingsFile
{
	tDocument mpDoc = std::make_unique<TiXmlDocument>();
	std::string msPath;
	bool mbChanged = false;
};

struct cProfile
{
	cSettingsFile mUser, mKeys;
};

static tDocument gpInit = std::make_unique<TiXmlDocument>();
static tDocument gvShipped[3];
static cSettingsFile gMain;
static std::vector<std::string> gvProfileNames;
static std::vector<cProfile> gvProfiles;
static int glProfile = -1;

//-----------------------------------------------------------------------

bool FileExists(const std::string &asPath) { std::error_code error; return fs::is_regular_file(fs::u8path(asPath), error); }
bool FolderExists(const std::string &asPath) { std::error_code error; return fs::is_directory(fs::u8path(asPath), error); }

static tDocument LoadDocument(const std::string &asPath)
{
	std::ifstream file(fs::u8path(asPath), std::ios::binary);
	if(!file) return nullptr;
	const std::string sText((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

	tDocument pDoc = std::make_unique<TiXmlDocument>();
	pDoc->Parse(sText.c_str());
	return pDoc->Error() || !pDoc->FirstChildElement() ? nullptr : std::move(pDoc);
}

static std::string GetValue(const TiXmlDocument *apDoc, const std::string &asSection, const std::string &asName, const std::string &asDefault)
{
	const TiXmlElement *pSection = apDoc ? apDoc->FirstChildElement(asSection.c_str()) : nullptr;
	const char *pValue = pSection ? pSection->Attribute(asName.c_str()) : nullptr;
	return pValue ? pValue : asDefault;
}

static std::string ToLower(std::string asText)
{
	for(char &c : asText) c = (char)std::tolower((unsigned char)c);
	return asText;
}

static cSettingsFile* GetFile(eFile aFile)
{
	if(aFile == eFile_Main) return &gMain;
	if(glProfile < 0) return nullptr;
	return aFile == eFile_User ? &gvProfiles[glProfile].mUser : &gvProfiles[glProfile].mKeys;
}

//-----------------------------------------------------------------------

std::string GetInit(const char *apSection, const char *apName, const char *apDefault)
{
	return GetValue(gpInit.get(), apSection, apName, apDefault);
}

std::string GetShipped(eFile aFile, const std::string &asSection, const std::string &asName, const std::string &asDefault)
{
	return GetValue(gvShipped[aFile].get(), asSection, asName, asDefault);
}

std::string Get(eFile aFile, const std::string &asSection, const std::string &asName, const std::string &asDefault)
{
	const cSettingsFile *pFile = GetFile(aFile);
	return GetValue(pFile ? pFile->mpDoc.get() : gvShipped[aFile].get(), asSection, asName, asDefault);
}

void Set(eFile aFile, const std::string &asSection, const std::string &asName, const std::string &asValue)
{
	cSettingsFile *pFile = GetFile(aFile);
	if(!pFile) return;

	TiXmlElement *pSection = pFile->mpDoc->FirstChildElement(asSection.c_str());
	if(!pSection) pSection = pFile->mpDoc->InsertEndChild(TiXmlElement(asSection.c_str()))->ToElement();

	const char *pOld = pSection->Attribute(asName.c_str());
	if(pOld && asValue == pOld) return;

	pSection->SetAttribute(asName.c_str(), asValue.c_str());
	pFile->mbChanged = true;
	gsStatus.clear();
}

bool GetBool(eFile aFile, const std::string &asSection, const std::string &asName, bool abDefault)
{
	return ToLower(Get(aFile, asSection, asName, abDefault ? "true" : "false")) == "true";
}

//-----------------------------------------------------------------------

const std::vector<std::string>& GetProfiles() { return gvProfileNames; }
int GetProfile() { return glProfile; }
void SetProfile(int alProfile) { glProfile = alProfile; }

// A file of the player, or a copy of the one that the game ships
static void LoadUserFile(cSettingsFile &aFile, const std::string &asPath, eFile aType)
{
	aFile.msPath = asPath;
	aFile.mbChanged = false;
	aFile.mpDoc = LoadDocument(asPath);
	if(aFile.mpDoc) return;
	if(FileExists(asPath)) gsStatus = "A settings file could not be read: " + asPath + ". These are the default settings.";
	aFile.mpDoc = gvShipped[aType] ? std::make_unique<TiXmlDocument>(*gvShipped[aType]) : std::make_unique<TiXmlDocument>();
}

void LoadSettings()
{
	gsStatus.clear();
	gpInit = LoadDocument(gsGameDir + "config/main_init.cfg");
	gvShipped[eFile_Main] = LoadDocument(gsGameDir + GetInit("ConfigFiles", "DefaultMainSettingsSDL2", "config/default_main_settings_sdl2.cfg"));
	gvShipped[eFile_User] = LoadDocument(gsGameDir + GetInit("ConfigFiles", "DefaultUserSettings", "config/default_user_settings.cfg"));
	gvShipped[eFile_Keys] = LoadDocument(gsGameDir + GetInit("ConfigFiles", "DefaultUserKeysSDL2", "config/default_user_keys_sdl2.cfg"));

	const std::string sFolder = GetDocumentsFolder() + "\\Amnesia\\" + GetInit("Directories", "MainSaveFolder", "Main") + "\\";
	LoadUserFile(gMain, sFolder + "main_settings.cfg", eFile_Main);
	if(!FileExists(gMain.msPath))
	{
		// The whole screen, the size 0 stands for the one of the desktop.
		Set(eFile_Main, "Screen", "Width", "0");
		Set(eFile_Main, "Screen", "Height", "0");
		Set(eFile_Main, "Screen", "FullScreen", "true");
		gMain.mbChanged = false;
	}

	gvProfileNames.clear();
	gvProfiles.clear();
	glProfile = -1;
	fs::file_time_type newest = fs::file_time_type::min();
	std::error_code error;
	for(const fs::directory_entry &entry : fs::directory_iterator(fs::u8path(sFolder), error))
	{
		if(!entry.is_directory(error)) continue;
		const std::string sProfile = entry.path().u8string() + "\\";
		cProfile profile;
		LoadUserFile(profile.mUser, sProfile + "user_settings.cfg", eFile_User);
		LoadUserFile(profile.mKeys, sProfile + "user_keys.cfg", eFile_Keys);

		// Start with the one that was played last.
		std::error_code timeError;
		const fs::file_time_type time = fs::last_write_time(fs::u8path(profile.mUser.msPath), timeError);
		if(glProfile < 0 || (!timeError && time > newest))
		{
			glProfile = (int)gvProfiles.size();
			if(!timeError) newest = time;
		}
		gvProfileNames.push_back(entry.path().filename().u8string());
		gvProfiles.push_back(std::move(profile));
	}
}

//-----------------------------------------------------------------------

static bool SaveFile(cSettingsFile &aFile)
{
	TiXmlPrinter printer;
	aFile.mpDoc->Accept(&printer);

	// A new file first, so that an error can not destroy the old one.
	const fs::path path = fs::u8path(aFile.msPath);
	fs::path newPath = path;
	newPath += ".new";
	std::error_code error;
	fs::create_directories(path.parent_path(), error);
	bool bWritten = false;
	{
		std::ofstream file(newPath, std::ios::binary | std::ios::trunc);
		file.write(printer.CStr(), (std::streamsize)printer.Size());
		file.close();
		bWritten = !file.fail();
	}
	if(bWritten) fs::rename(newPath, path, error);
	if(!bWritten || error)
	{
		gsStatus = "Could not save " + aFile.msPath + ".";
		return false;
	}
	aFile.mbChanged = false;
	return true;
}

bool HasChanges()
{
	if(gMain.mbChanged) return true;
	for(const cProfile &profile : gvProfiles) if(profile.mUser.mbChanged || profile.mKeys.mbChanged) return true;
	return false;
}

bool SaveSettings()
{
	// The first start also needs the file when nothing was changed.
	if((gMain.mbChanged || !FileExists(gMain.msPath)) && !SaveFile(gMain)) return false;
	for(cProfile &profile : gvProfiles)
	{
		if(profile.mUser.mbChanged && !SaveFile(profile.mUser)) return false;
		if(profile.mKeys.mbChanged && !SaveFile(profile.mKeys)) return false;
	}
	gsStatus = "Saved.";
	return true;
}
