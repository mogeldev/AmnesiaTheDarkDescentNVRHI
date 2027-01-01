/*
 * Copyright © 2009-2020 Frictional Games
 * 
 * This file is part of Amnesia: The Dark Descent.
 * 
 * Amnesia: The Dark Descent is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version. 

 * Amnesia: The Dark Descent is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with Amnesia: The Dark Descent.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "system/Platform.h"

#include "system/String.h"

#include "system/LowLevelSystem.h"

#include "SDL3/SDL.h"

#include "impl/TimerSDL.h"
#include "impl/ThreadSDL.h"
#include "impl/MutexSDL.h"

#include <set>
#include <algorithm>

namespace hpl {

	static std::vector<SDL_DisplayID> GetDisplays()
	{
		int lNum = 0;
		SDL_DisplayID *pDisplays = SDL_GetDisplays(&lNum);
		std::vector<SDL_DisplayID> vDisplays(pDisplays, pDisplays + lNum);
		SDL_free(pDisplays);
		return vDisplays;
	}

	//////////////////////////////////////////////////////////////////////////
	// APPLICATION
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	unsigned long cPlatform::GetApplicationTime()
	{
		return (unsigned long)SDL_GetTicks();
	}

	//-----------------------------------------------------------------------

	void cPlatform::Sleep ( const unsigned int alMillisecs )
	{
		SDL_Delay ( alMillisecs );
	}

	void cPlatform::CopyTextToClipboard(const tWString &asText)
	{
        tString tstr = cString::S16BitToUTF8(asText);
        SDL_SetClipboardText(tstr.c_str());
	}

	//-----------------------------------------------------------------------

	tWString cPlatform::LoadTextFromClipboard()
	{
        tWString tstr;
        if (SDL_HasClipboardText()) {
            // Gets utf8 encoded text
            char * clip = SDL_GetClipboardText();
            if (clip) {
                tstr = cString::UTF8ToWChar(clip);
                SDL_free(clip);
            }
        }
		return tstr;
	}

	void cPlatform::GetDisplayResolution(int alDisplay, int& alWidth, int& alHeight)
	{
		std::vector<SDL_DisplayID> vDisplays = GetDisplays();
		const SDL_DisplayMode *pDesktop = alDisplay < (int)vDisplays.size() ? SDL_GetDesktopDisplayMode(vDisplays[alDisplay]) : NULL;
		alWidth = pDesktop ? pDesktop->w : -1;
		alHeight = pDesktop ? pDesktop->h : -1;
	}

	//-----------------------------------------------------------------------
	void cPlatform::GetAvailableVideoModes(tVideoModeVec& avDestVidModes, int alMinBpp, int alMinRefreshRate)
	{
        std::vector<SDL_DisplayID> vDisplays = GetDisplays();

        std::set<cVideoMode, VideoComp> uniqVideoModes;

        for (int d=0; d<(int)vDisplays.size(); ++d)
        {
            const SDL_DisplayMode *pDesktop = SDL_GetDesktopDisplayMode(vDisplays[d]);
            if (pDesktop == NULL) continue;
            const SDL_DisplayMode &desktop = *pDesktop;

            int nmodes = 0;
            SDL_DisplayMode **pModes = SDL_GetFullscreenDisplayModes(vDisplays[d], &nmodes);
            for (int m = 0; m < nmodes; ++m)
            {
                const SDL_DisplayMode &mode = *pModes[m];

                if (SDL_BITSPERPIXEL(desktop.format) != (int)SDL_BITSPERPIXEL(mode.format))
                {
                    continue;
                }
                cVideoMode vidMode(
                                   d,
                                   cVector2l(mode.w, mode.h),
                                   SDL_BITSPERPIXEL(mode.format),
                                   1
                                   );
                uniqVideoModes.insert(vidMode);
            }
            SDL_free(pModes);
            // Add fullscreen desktop mode
            uniqVideoModes.insert(cVideoMode(d, cVector2l(0,0), SDL_BITSPERPIXEL(desktop.format), 1));
        }

        avDestVidModes.assign(uniqVideoModes.begin(), uniqVideoModes.end());
	}

    tWString cPlatform::GetDisplayName(int alDisplay)
    {
        std::vector<SDL_DisplayID> vDisplays = GetDisplays();
        const char *pName = alDisplay < (int)vDisplays.size() ? SDL_GetDisplayName(vDisplays[alDisplay]) : NULL;
        return cString::To16Char(pName ? pName : "");
    }

#ifndef HPL_MINIMAL
	//-----------------------------------------------------------------------

	iTimer * cPlatform::CreateTimer()
	{
		return hplNew(cTimerSDL, () );
	}


	//////////////////////////////////////////////////////////////////////////
	// THREADING
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------
	iThread* cPlatform::CreateThread(iThreadClass* apThreadClass)
	{
		iThread* pThread = hplNew(cThreadSDL, ());
		pThread->SetThreadClass(apThreadClass);

		return pThread;
	}

	//-----------------------------------------------------------------------

	iMutex* cPlatform::CreateMutEx()
	{
		return hplNew(cMutexSDL, ());
	}
#endif
}
