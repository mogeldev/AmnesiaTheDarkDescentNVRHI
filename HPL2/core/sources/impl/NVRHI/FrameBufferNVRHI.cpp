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

#include "FrameBufferNVRHI.h"

#include "LowLevelGraphicsNVRHI.h"
#include "TextureNVRHI.h"

#include "system/LowLevelSystem.h"

namespace hpl {

	//////////////////////////////////////////////////////////////////////////
	// DEPTH AND STENCIL BUFFER
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cDepthStencilBufferNVRHI::cDepthStencilBufferNVRHI(const cVector2l& avSize, int alDepthBits, int alStencilBits, cLowLevelGraphicsNVRHI *apGraphics)
		: iDepthStencilBuffer(avSize, alDepthBits, alStencilBits)
	{
		nvrhi::TextureDesc desc;
		desc.width = avSize.x;
		desc.height = avSize.y;
		if(alStencilBits > 0)		desc.format = apGraphics->GetContext()->GetDepthFormat();
		else if(alDepthBits == 16)	desc.format = nvrhi::Format::D16;
		else						desc.format = nvrhi::Format::D32;
		desc.debugName = "Depth stencil buffer";
		desc.isShaderResource = false;
		desc.isRenderTarget = true;
		desc.initialState = nvrhi::ResourceStates::DepthWrite;
		desc.keepInitialState = true;
		mpTexture = apGraphics->GetDevice()->createTexture(desc);
		if(!mpTexture)
		{
			Error("Could not create a depth buffer with %d depth bits and %d stencil bits\n", alDepthBits, alStencilBits);
			return;
		}
		apGraphics->GetCommandList()->clearDepthStencilTexture(mpTexture, nvrhi::AllSubresources, true, 1.0f, alStencilBits > 0, 0);
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// CONSTRUCTORS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cFrameBufferNVRHI::cFrameBufferNVRHI(const tString& asName, cLowLevelGraphicsNVRHI *apGraphics) : iFrameBuffer(asName, apGraphics)
	{
		mpGraphics = apGraphics;
	}

	//-----------------------------------------------------------------------

	cFrameBufferNVRHI::~cFrameBufferNVRHI()
	{
		mpGraphics->OnFrameBufferDestroyed(this);
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PUBLIC METHODS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cFrameBufferNVRHI::SetTexture2D(int alColorIdx, iTexture *apTexture, int alMipmapLevel)
	{
		if(apTexture && apTexture->GetType() != eTextureType_2D && apTexture->GetType() != eTextureType_Rect) return;
		Attach(mvColor[alColorIdx], apTexture, 0, alMipmapLevel);
		mpColorBuffer[alColorIdx] = apTexture;
	}

	void cFrameBufferNVRHI::SetTexture3D(int alColorIdx, iTexture *apTexture, int alZ, int alMipmapLevel)
	{
		if(apTexture && apTexture->GetType() != eTextureType_3D) return;
		Attach(mvColor[alColorIdx], apTexture, alZ, alMipmapLevel);
		mpColorBuffer[alColorIdx] = apTexture;
	}

	void cFrameBufferNVRHI::SetTextureCubeMap(int alColorIdx, iTexture *apTexture, int alFace, int alMipmapLevel)
	{
		if(apTexture && apTexture->GetType() != eTextureType_CubeMap) return;
		Attach(mvColor[alColorIdx], apTexture, alFace, alMipmapLevel);
		mpColorBuffer[alColorIdx] = apTexture;
	}

	//-----------------------------------------------------------------------

	void cFrameBufferNVRHI::SetDepthTexture2D(iTexture *apTexture, int alMipmapLevel)
	{
		if(apTexture && apTexture->GetType() != eTextureType_2D && apTexture->GetType() != eTextureType_Rect) return;
		Attach(mDepth, apTexture, 0, alMipmapLevel);
		mpDepthBuffer = apTexture;
	}

	void cFrameBufferNVRHI::SetDepthTextureCubeMap(iTexture *apTexture, int alFace, int alMipmapLevel)
	{
		if(apTexture && apTexture->GetType() != eTextureType_CubeMap) return;
		Attach(mDepth, apTexture, alFace, alMipmapLevel);
		mpDepthBuffer = apTexture;
	}

	//-----------------------------------------------------------------------

	void cFrameBufferNVRHI::SetDepthStencilBuffer(iDepthStencilBuffer* apBuffer)
	{
		mpFramebuffer = nullptr;
		mDepth = cAttachment();
		mDepth.mpSource = apBuffer;
		mpDepthBuffer = apBuffer && apBuffer->GetDepthBits() > 0 ? apBuffer : NULL;
		mpStencilBuffer = apBuffer && apBuffer->GetStencilBits() > 0 ? apBuffer : NULL;
		if(apBuffer) SetFirstSize(apBuffer->GetSize());
	}

	//-----------------------------------------------------------------------

	bool cFrameBufferNVRHI::CompileAndValidate()
	{
		mpFramebuffer = nullptr;
		if(GetFramebuffer()) return true;
		Error("Frame buffer '%s' is not complete!\n", msName.c_str());
		return false;
	}

	//-----------------------------------------------------------------------

	nvrhi::IFramebuffer* cFrameBufferNVRHI::GetFramebuffer()
	{
		nvrhi::FramebufferDesc desc;
		for(const cAttachment &color : mvColor)
		{
			nvrhi::ITexture *pTexture = GetTexture(color.mpSource);
			if(pTexture) desc.addColorAttachment(pTexture, nvrhi::TextureSubresourceSet(color.mlMipLevel, 1, color.mlSlice, 1));
		}
		nvrhi::ITexture *pDepth = GetTexture(mDepth.mpSource);
		if(pDepth) desc.setDepthAttachment(pDepth, nvrhi::TextureSubresourceSet(mDepth.mlMipLevel, 1, mDepth.mlSlice, 1));

		// A texture gets a new one on the GPU if it is created again.
		if(mpFramebuffer)
		{
			const nvrhi::FramebufferDesc &current = mpFramebuffer->getDesc();
			bool bSame = current.colorAttachments.size() == desc.colorAttachments.size() && current.depthAttachment.texture == pDepth;
			for(size_t i=0; bSame && i<desc.colorAttachments.size(); ++i)
				bSame = current.colorAttachments[i].texture == desc.colorAttachments[i].texture;
			if(bSame) return mpFramebuffer;
		}

		mpFramebuffer = nullptr;
		if(!desc.colorAttachments.empty() || pDepth) mpFramebuffer = mpGraphics->GetDevice()->createFramebuffer(desc);
		return mpFramebuffer;
	}

	//-----------------------------------------------------------------------

	unsigned int cFrameBufferNVRHI::GetAlphaTargets()
	{
		// The targets have no gaps, see GetFramebuffer.
		unsigned int lTargets = 0, lIndex = 0;
		for(const cAttachment &color : mvColor)
		{
			if(GetTexture(color.mpSource) == NULL) continue;
			if(static_cast<cTextureNVRHI*>(color.mpSource->ToTexture())->HasAlpha()) lTargets |= 1u << lIndex;
			++lIndex;
		}
		return lTargets;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PRIVATE METHODS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	nvrhi::ITexture* cFrameBufferNVRHI::GetTexture(iFrameBufferAttachment *apSource)
	{
		if(apSource == NULL) return NULL;
		if(iTexture *pTexture = apSource->ToTexture()) return static_cast<cTextureNVRHI*>(pTexture)->GetCurrentTexture();
		return static_cast<cDepthStencilBufferNVRHI*>(apSource->ToDepthStencilBuffer())->GetTexture();
	}

	//-----------------------------------------------------------------------

	void cFrameBufferNVRHI::Attach(cAttachment &aAttachment, iTexture *apTexture, int alSlice, int alMipLevel)
	{
		mpFramebuffer = nullptr;
		aAttachment.mpSource = apTexture;
		aAttachment.mlSlice = alSlice;
		aAttachment.mlMipLevel = alMipLevel;
		if(apTexture) SetFirstSize(apTexture->GetSizeInt2D());
	}

	//-----------------------------------------------------------------------

	void cFrameBufferNVRHI::SetFirstSize(const cVector2l &avSize)
	{
		if(mvSize.x > -1) return;
		mvSize = avSize;
	}

	//-----------------------------------------------------------------------

}
