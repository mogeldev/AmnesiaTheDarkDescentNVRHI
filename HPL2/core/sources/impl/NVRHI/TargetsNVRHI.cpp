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

// Part of cLowLevelGraphicsNVRHI: shared resources, frame buffers, copies and the screen

#include "LowLevelGraphicsNVRHI.h"

#include "FrameBufferNVRHI.h"
#include "TextureNVRHI.h"

#include "graphics/Bitmap.h"
#include "system/LowLevelSystem.h"

#include <nvrhi/utils.h>

#include <algorithm>

namespace hpl {

	static_assert(sizeof(cVertexStateNVRHI) == 576, "Has to match ShaderTranslatorNVRHI.cpp");
	static_assert(sizeof(cFragmentStateNVRHI) == 32, "Has to match ShaderTranslatorNVRHI.cpp");

	static const int klMaxCommandListsInFlight = 3;
	static const size_t klMaxPendingUpload = 64 * 1024 * 1024;

	//-----------------------------------------------------------------------

	// The rendered picture has row 0 at the bottom, the window has it at the top.
	static const char *gpPresentVertex = R"(#version 450
layout(location = 0) out vec2 uv;
void main()
{
	vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
	uv = p;
	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

	// The gamma is a property of the display in the OpenGL backend.
	static const char *gpPresentFragment = R"(#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform texture2D frameTexture;
layout(set = 0, binding = 128) uniform sampler frameSampler;
layout(std140, set = 0, binding = 256) uniform PresentState { vec4 gamma; };
void main()
{
	vec3 c = texture(sampler2D(frameTexture, frameSampler), uv).rgb;
	if(gamma.x <= 0.0) c = vec3(0.0);
	else if(gamma.x < 0.9999 || gamma.x > 1.0001) c = pow(max(c, vec3(0.0)), vec3(1.0 / gamma.x));
	outColor = vec4(c, 1.0);
}
)";

	// The part of the OpenGL pipeline that is used without a program, for example by the GUI
	static const char *gpFixedVertex = R"(#version 120
out float gl_ClipDistance[6];
void main()
{
	gl_Position = ftransform();
	gl_FrontColor = gl_Color;
	gl_TexCoord[0] = hplState.textureMatrix[0] * gl_MultiTexCoord0;
	gl_TexCoord[1] = hplState.textureMatrix[1] * gl_MultiTexCoord1;
	gl_TexCoord[2] = hplState.textureMatrix[2] * gl_MultiTexCoord2;
	vec4 eyePos = gl_ModelViewMatrix * gl_Vertex;
	for(int i=0; i<6; ++i)
		gl_ClipDistance[i] = ((hplState.masks.y >> i) & 1) != 0 ? dot(hplState.clipPlane[i], eyePos) : 1.0;
}
)";

	//////////////////////////////////////////////////////////////////////////
	// SETUP
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	bool cLowLevelGraphicsNVRHI::CreateSharedResources()
	{
		nvrhi::IDevice *pDevice = GetDevice();

		std::string sError;
		if(!mFixedVertexStage.CreateFromGame(pDevice, "Fixed vertex", gpFixedVertex, true, sError) ||
			!mPresentVertexStage.Create(pDevice, "Present vertex", gpPresentVertex, true, sError) ||
			!mPresentFragmentStage.Create(pDevice, "Present fragment", gpPresentFragment, false, sError))
		{
			Error("Could not create the shaders of the Vulkan backend: %.900s\n", sError.c_str());
			return false;
		}

		////////////////////////////////
		// All programs share one layout.
		nvrhi::BindingLayoutDesc layoutDesc;
		layoutDesc.visibility = nvrhi::ShaderType::AllGraphics;
		const size_t vSizes[eConstantBuffer_LastEnum] = { (size_t)klMaxUniformSize, (size_t)klMaxUniformSize,
															sizeof(cVertexStateNVRHI), sizeof(cFragmentStateNVRHI) };
		for(int i=0; i<eConstantBuffer_LastEnum; ++i)
		{
			layoutDesc.addItem(nvrhi::BindingLayoutItem::VolatileConstantBuffer(i));
			mvConstantBuffers[i] = pDevice->createBuffer(nvrhi::utils::CreateVolatileConstantBufferDesc(
									(uint32_t)vSizes[i], "Constants", klMaxDrawsPerCommandListNVRHI * (klMaxCommandListsInFlight + 1)));
			if(!mvConstantBuffers[i]) return false;
		}
		for(int i=0; i<klMaxShaderSamplers; ++i)
		{
			layoutDesc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(i));
			layoutDesc.addItem(nvrhi::BindingLayoutItem::Sampler(i));
		}
		mpBindingLayout = pDevice->createBindingLayout(layoutDesc);

		////////////////////////////////
		// Stand in for vertex attributes and textures that are not set
		nvrhi::BufferDesc bufferDesc;
		bufferDesc.byteSize = 16;
		bufferDesc.isVertexBuffer = true;
		bufferDesc.debugName = "Null vertices";
		bufferDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
		bufferDesc.keepInitialState = true;
		mpNullVertices = pDevice->createBuffer(bufferDesc);

		nvrhi::TextureDesc desc;
		desc.format = nvrhi::Format::RGBA8_UNORM;
		desc.debugName = "Black";
		desc.initialState = nvrhi::ResourceStates::ShaderResource;
		desc.keepInitialState = true;
		mpBlackTexture = pDevice->createTexture(desc);
		desc.dimension = nvrhi::TextureDimension::TextureCube;
		desc.arraySize = 6;
		mpBlackCube = pDevice->createTexture(desc);
		desc.dimension = nvrhi::TextureDimension::Texture3D;
		desc.arraySize = 1;
		mpBlackVolume = pDevice->createTexture(desc);
		desc.dimension = nvrhi::TextureDimension::Texture2D;
		desc.format = nvrhi::Format::D16;
		desc.isRenderTarget = true;
		mpWhiteDepth = pDevice->createTexture(desc);

		mpDefaultSampler = pDevice->createSampler(nvrhi::SamplerDesc());
		mpCompareSampler = pDevice->createSampler(nvrhi::SamplerDesc().setReductionType(nvrhi::SamplerReductionType::Comparison));

		////////////////////////////////
		// Present pass
		nvrhi::BindingLayoutDesc presentDesc;
		presentDesc.visibility = nvrhi::ShaderType::Pixel;
		presentDesc.bindings = { nvrhi::BindingLayoutItem::Texture_SRV(0), nvrhi::BindingLayoutItem::Sampler(0),
								nvrhi::BindingLayoutItem::VolatileConstantBuffer(0) };
		mpPresentLayout = pDevice->createBindingLayout(presentDesc);
		mpPresentConstants = pDevice->createBuffer(nvrhi::utils::CreateVolatileConstantBufferDesc(16, "Present constants", 16));

		if(!mpBindingLayout || !mpNullVertices || !mpBlackTexture || !mpBlackCube || !mpBlackVolume || !mpWhiteDepth ||
			!mpDefaultSampler || !mpCompareSampler || !mpPresentLayout || !mpPresentConstants) return false;

		////////////////////////////////
		// Undefined memory until now
		const unsigned char vBlack[4] = {0,0,0,255};
		mpCommandList->writeTexture(mpBlackTexture, 0, 0, vBlack, 4);
		for(int i=0; i<6; ++i) mpCommandList->writeTexture(mpBlackCube, i, 0, vBlack, 4);
		mpCommandList->writeTexture(mpBlackVolume, 0, 0, vBlack, 4, 4);
		mpCommandList->clearDepthStencilTexture(mpWhiteDepth, nvrhi::AllSubresources, true, 1.0f, false, 0);
		const float vNull[4] = {0,0,0,0};
		mpCommandList->writeBuffer(mpNullVertices, vNull, sizeof(vNull));
		mNullSlice.mpBuffer = mpNullVertices;
		mNullSlice.mlSize = sizeof(vNull);
		return true;
	}

	//-----------------------------------------------------------------------

	bool cLowLevelGraphicsNVRHI::CreateRenderTargets()
	{
		// The game draws to a texture, so that the screen can be copied and has its rows like all other targets.
		nvrhi::TextureDesc desc;
		desc.width = mvScreenSize.x;
		desc.height = mvScreenSize.y;
		desc.format = nvrhi::Format::RGBA8_UNORM;
		desc.debugName = "Screen color";
		desc.isRenderTarget = true;
		desc.initialState = nvrhi::ResourceStates::ShaderResource;
		desc.keepInitialState = true;
		mpColorTarget = GetDevice()->createTexture(desc);

		desc.format = mContext.GetDepthFormat();
		desc.debugName = "Screen depth";
		desc.isShaderResource = false;
		desc.initialState = nvrhi::ResourceStates::DepthWrite;
		mpDepthTarget = GetDevice()->createTexture(desc);
		if(!mpColorTarget || !mpDepthTarget) return false;

		mpScreenFramebuffer = GetDevice()->createFramebuffer(nvrhi::FramebufferDesc()
								.addColorAttachment(mpColorTarget).setDepthAttachment(mpDepthTarget));

		nvrhi::BindingSetDesc bindings;
		bindings.bindings = {
			nvrhi::BindingSetItem::Texture_SRV(0, mpColorTarget),
			nvrhi::BindingSetItem::Sampler(0, mpDefaultSampler),
			nvrhi::BindingSetItem::ConstantBuffer(0, mpPresentConstants)
		};
		mpPresentBindings = GetDevice()->createBindingSet(bindings, mpPresentLayout);
		return mpScreenFramebuffer && mpPresentBindings;
	}

	//-----------------------------------------------------------------------

	bool cLowLevelGraphicsNVRHI::CreatePresentPipeline(nvrhi::IFramebuffer *apFramebuffer)
	{
		const nvrhi::FramebufferInfoEx &info = apFramebuffer->getFramebufferInfo();
		if(mpPresentPipeline && mPresentFormat == info.colorFormats[0]) return true;

		nvrhi::GraphicsPipelineDesc desc;
		desc.primType = nvrhi::PrimitiveType::TriangleList;
		desc.VS = mPresentVertexStage.mpShader;
		desc.PS = mPresentFragmentStage.mpShader;
		desc.bindingLayouts = { mpPresentLayout };
		desc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
		desc.renderState.depthStencilState.depthTestEnable = false;
		desc.renderState.depthStencilState.depthWriteEnable = false;
		mpPresentPipeline = GetDevice()->createGraphicsPipeline(desc, info);
		mPresentFormat = info.colorFormats[0];
		return mpPresentPipeline != nullptr;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// FRAME BUFFER OPERATIONS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetCurrentFrameBuffer(iFrameBuffer* apFrameBuffer, const cVector2l &avPos, const cVector2l& avSize)
	{
		mpFrameBuffer = static_cast<cFrameBufferNVRHI*>(apFrameBuffer);
		mpCurrentTarget = mpFrameBuffer ? mpFrameBuffer->GetFramebuffer() : mpScreenFramebuffer.Get();
		mlAlphaTargets = mpFrameBuffer ? (unsigned char)mpFrameBuffer->GetAlphaTargets() : 0xFF;
		mlDrawTargets = 0xFF;
		if(mpCurrentTarget) mlTargetLayout = GetTargetLayout(mpCurrentTarget->getFramebufferInfo());

		mvFrameBufferTotalSize = mpFrameBuffer ? mpFrameBuffer->GetSize() : mvScreenSize;
		mvFrameBufferPos = avPos;
		mvFrameBufferSize = avSize;
		if(avSize.x < 0 || avSize.y < 0) mvFrameBufferSize = mvFrameBufferTotalSize;
	}

	iFrameBuffer* cLowLevelGraphicsNVRHI::GetCurrentFrameBuffer()
	{
		return mpFrameBuffer;
	}

	void cLowLevelGraphicsNVRHI::SetFrameBufferDrawTargets(int *apTargets, int alNumOfTargets)
	{
		mlDrawTargets = 0;
		for(int i=0; i<alNumOfTargets; ++i) mlDrawTargets |= 1 << apTargets[i];
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::ClearFrameBuffer(tClearFrameBufferFlag aFlags)
	{
		if(!mpCurrentTarget) return;
		const nvrhi::FramebufferInfoEx &info = mpCurrentTarget->getFramebufferInfo();
		const bool bHasDepth = info.depthFormat != nvrhi::Format::UNKNOWN;
		const bool bHasStencil = bHasDepth && nvrhi::getFormatInfo(info.depthFormat).hasStencil;

		// OpenGL only clears the bits that can be written.
		const bool bColor = (aFlags & eClearFrameBufferFlag_Color) && mState.mlColorMask != 0 && !info.colorFormats.empty();
		const bool bDepth = (aFlags & eClearFrameBufferFlag_Depth) && mState.mbDepthWrite && bHasDepth;
		const bool bStencil = (aFlags & eClearFrameBufferFlag_Stencil) && mState.mlStencilWriteMask != 0 && bHasStencil;
		const bool bPartColor = bColor && mState.mlColorMask != 0xF;
		const bool bPartStencil = bStencil && mState.mlStencilWriteMask != 0xFF;
		if(bPartColor || bPartStencil) DrawClear(bPartColor, bPartStencil);

		std::vector<VkClearAttachment> vAttachments;
		if(bColor && !bPartColor)
		{
			for(uint32_t i=0; i<(uint32_t)info.colorFormats.size(); ++i)
			{
				if((mlDrawTargets & (1 << i)) == 0) continue;
				VkClearAttachment attachment = {};
				attachment.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
				attachment.colorAttachment = i;
				attachment.clearValue.color.float32[0] = mClearColor.r;
				attachment.clearValue.color.float32[1] = mClearColor.g;
				attachment.clearValue.color.float32[2] = mClearColor.b;
				attachment.clearValue.color.float32[3] = (mlAlphaTargets & (1 << i)) ? mClearColor.a : 1.0f;
				vAttachments.push_back(attachment);
			}
		}
		if(bDepth || (bStencil && !bPartStencil))
		{
			VkClearAttachment attachment = {};
			if(bDepth)						attachment.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
			if(bStencil && !bPartStencil)	attachment.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
			attachment.clearValue.depthStencil.depth = std::min(std::max(mfClearDepth, 0.0f), 1.0f);
			attachment.clearValue.depthStencil.stencil = (uint32_t)mlClearStencil & 0xFF;
			vAttachments.push_back(attachment);
		}
		if(vAttachments.empty()) return;

		// The whole target is cleared, not only the viewport. It has to be active for the
		// command, so prepare a draw call but don't draw.
		VkClearRect rect = {};
		rect.layerCount = 1;
		rect.rect.extent.width = info.width;
		rect.rect.extent.height = info.height;
		if(mbScissor)
		{
			const int lX0 = std::min(std::max(mScissorRect.minX, 0), (int)info.width), lX1 = std::min(std::max(mScissorRect.maxX, lX0), (int)info.width);
			const int lY0 = std::min(std::max(mScissorRect.minY, 0), (int)info.height), lY1 = std::min(std::max(mScissorRect.maxY, lY0), (int)info.height);
			if(lX1 == lX0 || lY1 == lY0) return;
			rect.rect.offset.x = lX0;
			rect.rect.offset.y = lY0;
			rect.rect.extent.width = (uint32_t)(lX1 - lX0);
			rect.rect.extent.height = (uint32_t)(lY1 - lY0);
		}

		if(!PrepareDraw(nvrhi::PrimitiveType::TriangleList, cVertexArraysNVRHI(), NULL)) return;
		VkCommandBuffer commandBuffer = mpCommandList->getNativeObject(nvrhi::ObjectTypes::VK_CommandBuffer);
		mContext.vkCmdClearAttachments(commandBuffer, (uint32_t)vAttachments.size(), vAttachments.data(), 1, &rect);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::CopyFrameBufferToTexure(iTexture* apTex, const cVector2l &avPos,
							const cVector2l &avSize, const cVector2l &avTexOffset)
	{
		if(apTex==NULL) return;
		SetTexture(0, apTex);

		nvrhi::ITexture *pDest = static_cast<cTextureNVRHI*>(apTex)->GetCurrentTexture();
		if(pDest == NULL || !mpCurrentTarget || mpCurrentTarget->getDesc().colorAttachments.empty()) return;
		const nvrhi::FramebufferAttachment &source = mpCurrentTarget->getDesc().colorAttachments[0];
		if(source.texture == pDest) return;
		if(source.texture->getDesc().format != pDest->getDesc().format)
		{
			Error("Could not copy the frame buffer to the texture '%s', the format is different\n", apTex->GetName().c_str());
			return;
		}

		cVector2l vSize = avSize;
		if(vSize.x <= 0) vSize.x = mvFrameBufferSize.x;
		if(vSize.y <= 0) vSize.y = mvFrameBufferSize.y;

		// The rows go from bottom to top, both on the screen and in the texture.
		int lSrcX = mvFrameBufferPos.x + avPos.x, lSrcY = (mvFrameBufferTotalSize.y - vSize.y) - (mvFrameBufferPos.y + avPos.y);
		int lDestX = avTexOffset.x, lDestY = (apTex->GetHeight() - vSize.y) - avTexOffset.y;

		// Leave out everything outside of the screen and the texture
		const int lCutX = std::max(std::max(-lSrcX, -lDestX), 0), lCutY = std::max(std::max(-lSrcY, -lDestY), 0);
		lSrcX += lCutX; lDestX += lCutX;
		lSrcY += lCutY; lDestY += lCutY;
		const int lW = std::min(vSize.x - lCutX, std::min(mvFrameBufferTotalSize.x - lSrcX, apTex->GetWidth() - lDestX));
		const int lH = std::min(vSize.y - lCutY, std::min(mvFrameBufferTotalSize.y - lSrcY, apTex->GetHeight() - lDestY));
		if(lW <= 0 || lH <= 0) return;

		nvrhi::TextureSlice srcSlice, destSlice;
		srcSlice.x = lSrcX; srcSlice.y = lSrcY;
		destSlice.x = lDestX; destSlice.y = lDestY;
		srcSlice.width = destSlice.width = lW;
		srcSlice.height = destSlice.height = lH;
		srcSlice.mipLevel = source.subresources.baseMipLevel;
		srcSlice.arraySlice = source.subresources.baseArraySlice;
		mpCommandList->copyTexture(pDest, destSlice, source.texture, srcSlice);
	}

	//-----------------------------------------------------------------------

	cBitmap* cLowLevelGraphicsNVRHI::CopyFrameBufferToBitmap(const cVector2l &avScreenPos, const cVector2l &avScreenSize)
	{
		cVector2l vSize = avScreenSize;
		if(vSize.x <= 0) vSize.x = mvFrameBufferSize.x;
		if(vSize.y <= 0) vSize.y = mvFrameBufferSize.y;

		cBitmap *pBitmap = hplNew( cBitmap, () );
		pBitmap->CreateData(cVector3l(vSize.x, vSize.y, 1), ePixelFormat_RGBA, 0, 0);
		unsigned char *pDest = pBitmap->GetData(0,0)->mpData;
		memset(pDest, 0, (size_t)vSize.x * vSize.y * 4);

		if(!mpCurrentTarget || mpCurrentTarget->getDesc().colorAttachments.empty()) return pBitmap;
		const nvrhi::FramebufferAttachment &source = mpCurrentTarget->getDesc().colorAttachments[0];
		nvrhi::TextureDesc desc = source.texture->getDesc();
		if(desc.format != nvrhi::Format::RGBA8_UNORM || desc.dimension != nvrhi::TextureDimension::Texture2D)
		{
			Error("Could not read the frame buffer, only 8 bit colors are supported\n");
			return pBitmap;
		}

		nvrhi::StagingTextureHandle pStaging = GetDevice()->createStagingTexture(desc, nvrhi::CpuAccessMode::Read);
		if(!pStaging) return pBitmap;
		mpCommandList->copyTexture(pStaging, nvrhi::TextureSlice(), source.texture, nvrhi::TextureSlice());
		Submit();

		// Waits until the GPU is done with the copy.
		size_t lPitch = 0;
		const unsigned char *pSrc = (const unsigned char*)GetDevice()->mapStagingTexture(pStaging, nvrhi::TextureSlice(),
																	nvrhi::CpuAccessMode::Read, &lPitch);
		if(pSrc == NULL) return pBitmap;

		const int lSrcX = mvFrameBufferPos.x + avScreenPos.x;
		const int lSrcY = (mvFrameBufferTotalSize.y - vSize.y) - (mvFrameBufferPos.y + avScreenPos.y);
		const int lX0 = std::max(lSrcX, 0), lX1 = std::min(lSrcX + vSize.x, (int)desc.width);
		for(int y=0; y<vSize.y; ++y)
		{
			if(lSrcY+y < 0 || lSrcY+y >= (int)desc.height || lX1 <= lX0) continue;
			memcpy(pDest + ((size_t)y*vSize.x + (lX0-lSrcX))*4, pSrc + lPitch*(lSrcY+y) + (size_t)lX0*4, (size_t)(lX1-lX0)*4);
		}
		GetDevice()->unmapStagingTexture(pStaging);
		return pBitmap;
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::WaitAndFinishRendering()
	{
		Submit();
		mContext.WaitIdle();
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SwapBuffers()
	{
		// Nothing can be shown while the window is minimized, but the frame ends anyway.
		nvrhi::IFramebuffer *pWindow = mContext.BeginPresent();
		if(pWindow && !CreatePresentPipeline(pWindow)) FatalError("Could not create the pipeline for the window\n");
		if(pWindow)
		{
			const float vGamma[4] = { mfGammaCorrection, 0, 0, 0 };
			mpCommandList->writeBuffer(mpPresentConstants, vGamma, sizeof(vGamma));

			nvrhi::GraphicsState state;
			state.pipeline = mpPresentPipeline;
			state.framebuffer = pWindow;
			state.bindings = { mpPresentBindings };
			state.viewport.addViewportAndScissorRect(pWindow->getFramebufferInfo().getViewport());
			mpCommandList->setGraphicsState(state);
			mpCommandList->draw(nvrhi::DrawArguments().setVertexCount(3));
			mContext.SignalPresent();
		}

		const uint64_t lSubmission = Submit();
		if(pWindow) mContext.EndPresent(lSubmission);
		mpGeometryHeap->EndFrame(lSubmission);

		++mlFrame;
		if(mlFrame == 0) ++mlFrame;
		// Arrays that change often have to be written again for the next frame.
		mbBoundArraysOutdated = true;

		if(mlFrame % 256 == 0)
		{
			for(auto it = m_mapBindingSets.begin(); it != m_mapBindingSets.end(); )
			{
				if(mlFrame - it->second.mlLastFrame > 256)	it = m_mapBindingSets.erase(it);
				else										++it;
			}
		}
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// COMMAND LIST
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::OpenCommandList()
	{
		mpCommandList->open();
		++mlCommandListId;
		mlPendingUpload = 0;
		mlDrawsInCommandList = 0;
		mbConstantsLost = true;
	}

	//-----------------------------------------------------------------------

	uint64_t cLowLevelGraphicsNVRHI::Submit()
	{
		mpCommandList->close();
		const uint64_t lId = GetDevice()->executeCommandList(mpCommandList);
		mvSubmissions.push_back(lId);

		// This also keeps the CPU from running ahead of the GPU.
		while((int)mvSubmissions.size() > klMaxCommandListsInFlight)
		{
			mContext.WaitForSubmission(mvSubmissions.front());
			mvSubmissions.pop_front();
		}

		GetDevice()->runGarbageCollection();
		OpenCommandList();
		return lId;
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::OnUpload(size_t alSize)
	{
		mlPendingUpload += alSize;
		if(mlPendingUpload > klMaxPendingUpload && !mbQueryActive) Submit();
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::BeginQuery(VkQueryPool aPool, uint32_t alIndex)
	{
		// The query spans whole render passes, so it must begin outside of one.
		mpCommandList->clearState();
		VkCommandBuffer commandBuffer = mpCommandList->getNativeObject(nvrhi::ObjectTypes::VK_CommandBuffer);
		mContext.vkCmdBeginQuery(commandBuffer, aPool, alIndex, VK_QUERY_CONTROL_PRECISE_BIT);
		mbQueryActive = true;
	}

	void cLowLevelGraphicsNVRHI::EndQuery(VkQueryPool aPool, uint32_t alIndex)
	{
		mpCommandList->clearState();
		VkCommandBuffer commandBuffer = mpCommandList->getNativeObject(nvrhi::ObjectTypes::VK_CommandBuffer);
		mContext.vkCmdEndQuery(commandBuffer, aPool, alIndex);
		mbQueryActive = false;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// DESTROYED DATA
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::OnTextureDestroyed(cTextureNVRHI *apTexture)
	{
		for(cTextureUnit &unit : mvUnits)
		{
			for(cTextureNVRHI *&pBound : unit.mvBound) if(pBound == apTexture) pBound = NULL;
			if(unit.mpEnabled == apTexture) unit.mpEnabled = NULL;
		}
	}

	void cLowLevelGraphicsNVRHI::OnFrameBufferDestroyed(cFrameBufferNVRHI *apFrameBuffer)
	{
		if(mpFrameBuffer == apFrameBuffer) SetCurrentFrameBuffer(NULL);
	}

	void cLowLevelGraphicsNVRHI::OnProgramDestroyed(cGpuProgramNVRHI *apProgram)
	{
		if(mpProgram == apProgram) mpProgram = NULL;
		if(mpWrittenProgram == apProgram) mpWrittenProgram = NULL;
	}

	//-----------------------------------------------------------------------

}
