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

#ifndef HPL_SDL_WINDOW_H
#define HPL_SDL_WINDOW_H

#include "SDL3/SDL.h"

#include "math/MathTypes.h"
#include "system/SystemTypes.h"

namespace hpl {

	/**
	 * Creates the window of a render backend.
	 * \param avSize 0 x 0 is a borderless window with the size of the desktop
	 * \param alDisplay index of the display, as it is saved in the settings
	 * \param aBackendFlags SDL_WINDOW_OPENGL or SDL_WINDOW_VULKAN
	 * \return NULL if it failed, see SDL_GetError
	 */
	SDL_Window* CreateSDLWindow(const tString &asCaption, const cVector2l &avSize, int alDisplay, bool abFullscreen,
								SDL_WindowFlags aBackendFlags);

};
#endif // HPL_SDL_WINDOW_H
