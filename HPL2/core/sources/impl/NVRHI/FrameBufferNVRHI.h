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

#ifndef HPL_FRAME_BUFFER_NVRHI_H
#define HPL_FRAME_BUFFER_NVRHI_H

#include "graphics/FrameBuffer.h"

#include <nvrhi/nvrhi.h>

namespace hpl {

	class cLowLevelGraphicsNVRHI;

	//-----------------------------------------------

	class cDepthStencilBufferNVRHI : public iDepthStencilBuffer
	{
	public:
		cDepthStencilBufferNVRHI(const cVector2l& avSize, int alDepthBits, int alStencilBits, cLowLevelGraphicsNVRHI *apGraphics);

		nvrhi::ITexture* GetTexture(){ return mpTexture; }

	private:
		nvrhi::TextureHandle mpTexture;
	};

	//-----------------------------------------------

	class cFrameBufferNVRHI : public iFrameBuffer
	{
	public:
		cFrameBufferNVRHI(const tString& asName, cLowLevelGraphicsNVRHI *apGraphics);
		~cFrameBufferNVRHI();

		void SetTexture2D(int alColorIdx, iTexture *apTexture, int alMipmapLevel=0);
		void SetTexture3D(int alColorIdx, iTexture *apTexture, int alZ, int alMipmapLevel=0);
		void SetTextureCubeMap(int alColorIdx, iTexture *apTexture, int alFace, int alMipmapLevel=0);

		void SetDepthTexture2D(iTexture *apTexture, int alMipmapLevel=0);
		void SetDepthTextureCubeMap(iTexture *apTexture, int alFace, int alMipmapLevel=0);

		void SetDepthStencilBuffer(iDepthStencilBuffer* apBuffer);

		bool CompileAndValidate();
		void PostBindUpdate(){}

		///// NVRHI Specific ////////////////////////////

		/** NULL if it can not be used */
		nvrhi::IFramebuffer* GetFramebuffer();
		/** Bit per color target that has a real alpha channel */
		unsigned int GetAlphaTargets();

	private:
		struct cAttachment
		{
			iFrameBufferAttachment *mpSource = NULL;
			int mlMipLevel = 0;
			int mlSlice = 0;
		};

		static nvrhi::ITexture* GetTexture(iFrameBufferAttachment *apSource);
		void Attach(cAttachment &aAttachment, iTexture *apTexture, int alSlice, int alMipLevel);
		void SetFirstSize(const cVector2l &avSize);

		cLowLevelGraphicsNVRHI *mpGraphics;

		cAttachment mvColor[kMaxDrawColorBuffers];
		cAttachment mDepth;

		nvrhi::FramebufferHandle mpFramebuffer;
	};

};
#endif // HPL_FRAME_BUFFER_NVRHI_H
