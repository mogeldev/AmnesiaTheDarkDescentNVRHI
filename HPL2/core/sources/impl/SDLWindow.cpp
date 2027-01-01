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

#include "impl/SDLWindow.h"

#include "system/LowLevelSystem.h"

namespace hpl {

	//-----------------------------------------------------------------------

	static SDL_DisplayID GetDisplayFromIndex(int alDisplay)
	{
		int lNum = 0;
		SDL_DisplayID *pDisplays = SDL_GetDisplays(&lNum);
		const SDL_DisplayID display = alDisplay >= 0 && alDisplay < lNum ? pDisplays[alDisplay] : SDL_GetPrimaryDisplay();
		SDL_free(pDisplays);
		return display;
	}

	//-----------------------------------------------------------------------

	SDL_Window* CreateSDLWindow(const tString &asCaption, const cVector2l &avSize, int alDisplay, bool abFullscreen,
								SDL_WindowFlags aBackendFlags)
	{
		const bool bDesktop = avSize.x == 0 && avSize.y == 0;
		const cVector2l vSize = bDesktop ? cVector2l(800,600) : avSize;
		const SDL_DisplayID display = GetDisplayFromIndex(alDisplay);

		// Hidden until it is complete, otherwise a small window is visible before full screen.
		SDL_Window *pWindow = SDL_CreateWindow(asCaption.c_str(), vSize.x, vSize.y, aBackendFlags | SDL_WINDOW_HIDDEN);
		if(pWindow == NULL) return NULL;
		SDL_SetWindowPosition(pWindow, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));

		if(bDesktop || abFullscreen)
		{
			// Without a display mode SDL uses a borderless window with the size of the desktop.
			SDL_DisplayMode mode;
			if(bDesktop == false &&
				(SDL_GetClosestFullscreenDisplayMode(display, vSize.x, vSize.y, 0, false, &mode) == false ||
				SDL_SetWindowFullscreenMode(pWindow, &mode) == false))
			{
				Warning("No display mode for %d x %d, using the one of the desktop: %s\n", vSize.x, vSize.y, SDL_GetError());
			}
			if(SDL_SetWindowFullscreen(pWindow, true) == false) Warning("Could not use full screen: %s\n", SDL_GetError());
		}

		SDL_ShowWindow(pWindow);
		// The size is only final after this.
		SDL_SyncWindow(pWindow);

		// SDL3 does not send typed text on its own.
		SDL_StartTextInput(pWindow);
		return pWindow;
	}

	//-----------------------------------------------------------------------

}
