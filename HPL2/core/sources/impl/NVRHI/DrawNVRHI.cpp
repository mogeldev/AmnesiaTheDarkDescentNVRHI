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

// Part of cLowLevelGraphicsNVRHI: draw calls and the pipelines for them

#include "LowLevelGraphicsNVRHI.h"

#include "TextureNVRHI.h"

#include "math/Math.h"
#include "system/LowLevelSystem.h"

#include <algorithm>
#include <cmath>

namespace hpl {

	// 3 position, 4 color, 3 texture coordinate and 3 normal floats
	static const int klBatchStride = 13;

	//////////////////////////////////////////////////////////////////////////
	// CONVERSION
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	static nvrhi::BlendFactor ToBlendFactor(unsigned char alFunc)
	{
		switch(alFunc)
		{
		case eBlendFunc_Zero:					return nvrhi::BlendFactor::Zero;
		case eBlendFunc_SrcColor:				return nvrhi::BlendFactor::SrcColor;
		case eBlendFunc_OneMinusSrcColor:		return nvrhi::BlendFactor::InvSrcColor;
		case eBlendFunc_DestColor:				return nvrhi::BlendFactor::DstColor;
		case eBlendFunc_OneMinusDestColor:		return nvrhi::BlendFactor::InvDstColor;
		case eBlendFunc_SrcAlpha:				return nvrhi::BlendFactor::SrcAlpha;
		case eBlendFunc_OneMinusSrcAlpha:		return nvrhi::BlendFactor::InvSrcAlpha;
		case eBlendFunc_DestAlpha:				return nvrhi::BlendFactor::DstAlpha;
		case eBlendFunc_OneMinusDestAlpha:		return nvrhi::BlendFactor::InvDstAlpha;
		case eBlendFunc_SrcAlphaSaturate:		return nvrhi::BlendFactor::SrcAlphaSaturate;
		default:								return nvrhi::BlendFactor::One;
		}
	}

	// eDepthTestFunc and eStencilFunc have the same order.
	static nvrhi::ComparisonFunc ToComparison(unsigned char alFunc)
	{
		switch(alFunc)
		{
		case eDepthTestFunc_Never:			return nvrhi::ComparisonFunc::Never;
		case eDepthTestFunc_Less:			return nvrhi::ComparisonFunc::Less;
		case eDepthTestFunc_LessOrEqual:	return nvrhi::ComparisonFunc::LessOrEqual;
		case eDepthTestFunc_Greater:		return nvrhi::ComparisonFunc::Greater;
		case eDepthTestFunc_GreaterOrEqual:	return nvrhi::ComparisonFunc::GreaterOrEqual;
		case eDepthTestFunc_Equal:			return nvrhi::ComparisonFunc::Equal;
		case eDepthTestFunc_NotEqual:		return nvrhi::ComparisonFunc::NotEqual;
		default:							return nvrhi::ComparisonFunc::Always;
		}
	}

	static nvrhi::StencilOp ToStencilOp(unsigned char alOp)
	{
		switch(alOp)
		{
		case eStencilOp_Zero:			return nvrhi::StencilOp::Zero;
		case eStencilOp_Replace:		return nvrhi::StencilOp::Replace;
		case eStencilOp_Increment:		return nvrhi::StencilOp::IncrementAndClamp;
		case eStencilOp_Decrement:		return nvrhi::StencilOp::DecrementAndClamp;
		case eStencilOp_Invert:			return nvrhi::StencilOp::Invert;
		case eStencilOp_IncrementWrap:	return nvrhi::StencilOp::IncrementAndWrap;
		case eStencilOp_DecrementWrap:	return nvrhi::StencilOp::DecrementAndWrap;
		default:						return nvrhi::StencilOp::Keep;
		}
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PIPELINES AND BINDINGS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::WriteConstants(eConstantBuffer aBuffer, const void *apData)
	{
		const size_t vSizes[eConstantBuffer_LastEnum] = { (size_t)klMaxUniformSize, (size_t)klMaxUniformSize,
															sizeof(cVertexStateNVRHI), sizeof(cFragmentStateNVRHI) };
		mpCommandList->writeBuffer(mvConstantBuffers[aBuffer], apData, vSizes[aBuffer]);
	}

	//-----------------------------------------------------------------------

	const cShaderStageNVRHI* cLowLevelGraphicsNVRHI::GetFixedFragmentStage(cTextureNVRHI **apTextures)
	{
		// 4 bits per unit: 0 is off, otherwise the type + 1, and 8 for textures that only have alpha
		unsigned int lKey = 0;
		for(int i=0; i<klFixedUnitsNVRHI; ++i)
		{
			if(apTextures[i] == NULL) continue;
			const ePixelFormat format = apTextures[i]->GetPixelFormat();
			const bool bOnlyAlpha = format == ePixelFormat_Alpha || format == ePixelFormat_Alpha16 || format == ePixelFormat_Alpha32;
			lKey |= (unsigned int)((apTextures[i]->GetType() + 1) | (bOnlyAlpha ? 8 : 0)) << (i*4);
		}
		auto it = m_mapFixedFragmentStages.find(lKey);
		if(it != m_mapFixedFragmentStages.end()) return it->second.mpShader ? &it->second : NULL;

		// The default texture environment multiplies the colors. Alpha textures leave the color as it is.
		std::string sUniforms, sCode;
		for(int i=0; i<klFixedUnitsNVRHI; ++i)
		{
			const unsigned int lUnit = (lKey >> (i*4)) & 15;
			if(lUnit == 0) continue;
			const std::string sIndex = std::to_string(i), sName = "aTexture" + sIndex;
			const std::string sCoord = "(gl_TexCoord[" + sIndex + "].xyz / gl_TexCoord[" + sIndex + "].w)";
			std::string sType, sSample;
			switch((lUnit & 7) - 1)
			{
			case eTextureType_1D:		sType = "sampler1D";		sSample = "texture1D(" + sName + ", " + sCoord + ".x)"; break;
			case eTextureType_Rect:		sType = "sampler2DRect";	sSample = "texture2DRect(" + sName + ", " + sCoord + ".xy)"; break;
			case eTextureType_CubeMap:	sType = "samplerCube";		sSample = "textureCube(" + sName + ", " + sCoord + ")"; break;
			case eTextureType_3D:		sType = "sampler3D";		sSample = "texture3D(" + sName + ", " + sCoord + ")"; break;
			default:					sType = "sampler2D";		sSample = "texture2D(" + sName + ", " + sCoord + ".xy)"; break;
			}
			sUniforms += "uniform " + sType + " " + sName + ";\n";
			sCode += (lUnit & 8) ? "\tvColor.a *= " + sSample + ".a;\n" : "\tvColor *= " + sSample + ";\n";
		}
		const std::string sSource = "#version 120\n" + sUniforms + "void main()\n{\n\tvec4 vColor = gl_Color;\n" + sCode +
									"\tgl_FragColor = vColor;\n}\n";

		cShaderStageNVRHI &stage = m_mapFixedFragmentStages[lKey];
		std::string sError;
		if(!stage.CreateFromGame(GetDevice(), "Fixed fragment", sSource, false, sError))
		{
			Error("Could not create a shader for drawing without a program: %.900s\n", sError.c_str());
			stage = cShaderStageNVRHI();
			return NULL;
		}
		return &stage;
	}

	//-----------------------------------------------------------------------

	unsigned int cLowLevelGraphicsNVRHI::GetInputLayout(const cVertexArraysNVRHI &aArrays)
	{
		unsigned int lKey = aArrays.mlStride << 16;
		for(int i=0; i<eVertexAttributeNVRHI_LastEnum; ++i)
			if(aArrays.mvElements[i]) lKey |= (unsigned int)(aArrays.mvElements[i] - 1) << (i*2);

		nvrhi::InputLayoutHandle &pLayout = m_mapInputLayouts[lKey];
		if(!pLayout)
		{
			nvrhi::VertexAttributeDesc vDescs[eVertexAttributeNVRHI_LastEnum];
			for(int i=0; i<eVertexAttributeNVRHI_LastEnum; ++i)
			{
				const int lElements = aArrays.mvElements[i];
				vDescs[i].name = "ATTRIBUTE" + std::to_string(i);
				vDescs[i].bufferIndex = i;
				vDescs[i].format = lElements == 2 ? nvrhi::Format::RG32_FLOAT :
									(lElements == 3 ? nvrhi::Format::RGB32_FLOAT : nvrhi::Format::RGBA32_FLOAT);
				// All vertices read the same null vertex if there is no array.
				if(lElements) vDescs[i].elementStride = aArrays.mlStride ? aArrays.mlStride : lElements * (uint32_t)sizeof(float);
			}
			pLayout = GetDevice()->createInputLayout(vDescs, eVertexAttributeNVRHI_LastEnum, mFixedVertexStage.mpShader);
		}
		return lKey;
	}

	//-----------------------------------------------------------------------

	unsigned int cLowLevelGraphicsNVRHI::GetTargetLayout(const nvrhi::FramebufferInfoEx &aInfo)
	{
		std::vector<int> vKey(1, (int)aInfo.depthFormat);
		for(nvrhi::Format format : aInfo.colorFormats) vKey.push_back((int)format);
		return m_mapTargetLayouts.insert(std::make_pair(vKey, (unsigned int)m_mapTargetLayouts.size())).first->second;
	}

	//-----------------------------------------------------------------------

	nvrhi::IGraphicsPipeline* cLowLevelGraphicsNVRHI::GetPipeline(const cPipelineState &aState, const nvrhi::FramebufferInfoEx &aInfo)
	{
		nvrhi::GraphicsPipelineHandle &pPipeline = m_mapPipelines[aState];
		if(pPipeline) return pPipeline;

		nvrhi::GraphicsPipelineDesc desc;
		desc.primType = (nvrhi::PrimitiveType)aState.mlPrimitive;
		desc.inputLayout = m_mapInputLayouts[aState.mlVertexLayout];
		desc.VS = aState.mpVertexShader;
		desc.PS = aState.mpFragmentShader;
		desc.bindingLayouts = { mpBindingLayout };

		for(size_t i=0; i<aInfo.colorFormats.size(); ++i)
		{
			nvrhi::BlendState::RenderTarget &blend = desc.renderState.blendState.targets[i];
			unsigned int lMask = (aState.mlDrawTargets & (1 << i)) ? aState.mlColorMask : 0;
			if((aState.mlAlphaTargets & (1 << i)) == 0) lMask &= 7;
			blend.colorWriteMask = (nvrhi::ColorMask)lMask;
			blend.blendEnable = aState.mbBlend;
			blend.srcBlend = ToBlendFactor(aState.mlSrcColor);
			blend.destBlend = ToBlendFactor(aState.mlDestColor);
			blend.srcBlendAlpha = ToBlendFactor(aState.mlSrcAlpha);
			blend.destBlendAlpha = ToBlendFactor(aState.mlDestAlpha);
		}

		nvrhi::DepthStencilState &depth = desc.renderState.depthStencilState;
		depth.depthTestEnable = aState.mbDepthTest;
		depth.depthWriteEnable = aState.mbDepthWrite;
		depth.depthFunc = ToComparison(aState.mlDepthFunc);
		depth.stencilEnable = aState.mbStencil;
		depth.stencilReadMask = aState.mlStencilReadMask;
		depth.stencilWriteMask = aState.mlStencilWriteMask;
		depth.dynamicStencilRef = true;
		nvrhi::DepthStencilState::StencilOpDesc *vFaces[2] = { &depth.frontFaceStencil, &depth.backFaceStencil };
		for(int i=0; i<2; ++i)
		{
			vFaces[i]->stencilFunc = ToComparison(aState.mvStencil[i].mlFunc);
			vFaces[i]->failOp = ToStencilOp(aState.mvStencil[i].mlFail);
			vFaces[i]->depthFailOp = ToStencilOp(aState.mvStencil[i].mlDepthFail);
			vFaces[i]->passOp = ToStencilOp(aState.mvStencil[i].mlPass);
		}

		nvrhi::RasterState &raster = desc.renderState.rasterState;
		raster.cullMode = aState.mbCull ? nvrhi::RasterCullMode::Back : nvrhi::RasterCullMode::None;
		// The rows of the picture are upside down for Vulkan, which turns the winding around.
		raster.frontCounterClockwise = !aState.mbFrontIsCCW;
		raster.depthClipEnable = true;
		raster.scissorEnable = true;
		raster.depthBias = aState.mlDepthBias;
		raster.slopeScaledDepthBias = aState.mfSlopeBias;

		pPipeline = GetDevice()->createGraphicsPipeline(desc, aInfo);
		if(!pPipeline) Error("Could not create a graphics pipeline\n");
		return pPipeline;
	}

	//-----------------------------------------------------------------------

	nvrhi::IBindingSet* cLowLevelGraphicsNVRHI::GetBindingSet(const cBindingKey &aKey)
	{
		cCachedBindingSet &cached = m_mapBindingSets[aKey];
		cached.mlLastFrame = mlFrame;
		if(!cached.mpSet)
		{
			nvrhi::BindingSetDesc desc;
			for(int i=0; i<eConstantBuffer_LastEnum; ++i)
				desc.addItem(nvrhi::BindingSetItem::ConstantBuffer(i, mvConstantBuffers[i]));
			for(int i=0; i<klMaxShaderSamplers; ++i)
			{
				desc.addItem(nvrhi::BindingSetItem::Texture_SRV(i, aKey.mvTextures[i]));
				desc.addItem(nvrhi::BindingSetItem::Sampler(i, aKey.mvSamplers[i]));
			}
			cached.mpSet = GetDevice()->createBindingSet(desc, mpBindingLayout);
		}
		return cached.mpSet;
	}

	//-----------------------------------------------------------------------

	nvrhi::ISampler* cLowLevelGraphicsNVRHI::GetCachedSampler(const nvrhi::SamplerDesc &aDesc)
	{
		const std::vector<float> vKey = {
			(float)aDesc.minFilter, (float)aDesc.magFilter, (float)aDesc.mipFilter, aDesc.maxAnisotropy,
			(float)aDesc.addressU, (float)aDesc.addressV, (float)aDesc.addressW, (float)aDesc.reductionType
		};
		nvrhi::SamplerHandle &pSampler = m_mapSamplers[vKey];
		if(!pSampler) pSampler = GetDevice()->createSampler(aDesc);
		return pSampler;
	}

	//-----------------------------------------------------------------------

	bool cLowLevelGraphicsNVRHI::PrepareDraw(nvrhi::PrimitiveType aType, const cVertexArraysNVRHI &aArrays, const cGeometrySlice *apIndices)
	{
		if(!mpCurrentTarget || mvFrameBufferSize.x <= 0 || mvFrameBufferSize.y <= 0) return false;
		const nvrhi::FramebufferInfoEx &info = mpCurrentTarget->getFramebufferInfo();

		nvrhi::Rect scissor((int)info.width, (int)info.height);
		if(mbScissor)
		{
			scissor.minX = std::min(std::max(mScissorRect.minX, 0), scissor.maxX);
			scissor.minY = std::min(std::max(mScissorRect.minY, 0), scissor.maxY);
			scissor.maxX = std::min(mScissorRect.maxX, scissor.maxX);
			scissor.maxY = std::min(mScissorRect.maxY, scissor.maxY);
			if(scissor.maxX <= scissor.minX || scissor.maxY <= scissor.minY) return false;
		}

		if(mlDrawsInCommandList >= klMaxDrawsPerCommandListNVRHI && !mbQueryActive) Submit();
		++mlDrawsInCommandList;

		////////////////////////////////
		// Shaders
		cGpuProgramNVRHI *pProgram = mpProgram && mpProgram->IsLinked() ? mpProgram : NULL;
		cTextureNVRHI *vFixedTextures[klFixedUnitsNVRHI];
		for(int i=0; i<klFixedUnitsNVRHI; ++i)
		{
			vFixedTextures[i] = mvUnits[i].mpEnabled;
			if(vFixedTextures[i] && vFixedTextures[i]->GetCurrentTexture() == NULL) vFixedTextures[i] = NULL;
		}
		const cShaderStageNVRHI *pVertexStage = pProgram ? &pProgram->GetStage(eGpuShaderType_Vertex) : &mFixedVertexStage;
		const cShaderStageNVRHI *pFragmentStage = pProgram ? &pProgram->GetStage(eGpuShaderType_Fragment) : GetFixedFragmentStage(vFixedTextures);
		if(pFragmentStage == NULL) return false;

		////////////////////////////////
		// State of the vertex stage
		const cMatrixNVRHI &modelView = mvModelView.back();
		if(memcmp(&modelView, &mVertexState.mModelView, sizeof(modelView)) != 0 || mVertexState.mNormalMatrix.m[15] == 0)
		{
			mVertexState.mModelView = modelView;
			mVertexState.mNormalMatrix = TransposeNVRHI(InvertNVRHI(modelView));
		}
		mVertexState.mModelViewProj = MultiplyNVRHI(mvProjection.back(), modelView);
		for(int i=0; i<klFixedUnitsNVRHI; ++i) mVertexState.mvTextureMatrix[i] = mvUnits[i].mvMatrixStack.back();
		mVertexState.mlAttributeMask = 0;
		for(int i=0; i<eVertexAttributeNVRHI_LastEnum; ++i)
			if(aArrays.mvElements[i]) mVertexState.mlAttributeMask |= 1 << i;

		if(mbConstantsLost || memcmp(&mVertexState, &mWrittenVertexState, sizeof(mVertexState)) != 0)
		{
			WriteConstants(eConstantBuffer_VertexState, &mVertexState);
			mWrittenVertexState = mVertexState;
		}
		if(mbConstantsLost || memcmp(&mFragmentState, &mWrittenFragmentState, sizeof(mFragmentState)) != 0)
		{
			WriteConstants(eConstantBuffer_FragmentState, &mFragmentState);
			mWrittenFragmentState = mFragmentState;
		}

		////////////////////////////////
		// Uniforms of the program
		for(int i=0; i<eGpuShaderType_LastEnum; ++i)
		{
			const eConstantBuffer buffer = i == eGpuShaderType_Vertex ? eConstantBuffer_VertexUniforms : eConstantBuffer_FragmentUniforms;
			if(pProgram && (mbConstantsLost || pProgram->mvUniformsDirty[i] || mpWrittenProgram != pProgram))
			{
				WriteConstants(buffer, pProgram->GetUniformData(i));
				pProgram->mvUniformsDirty[i] = false;
			}
			else if(pProgram == NULL && mbConstantsLost)
			{
				static const unsigned char vZero[klMaxUniformSize] = {};
				WriteConstants(buffer, vZero);
			}
		}
		if(pProgram)				mpWrittenProgram = pProgram;
		else if(mbConstantsLost)	mpWrittenProgram = NULL;
		mbConstantsLost = false;

		////////////////////////////////
		// Textures
		cBindingKey bindings;
		for(int i=0; i<klMaxShaderSamplers; ++i)
		{
			bindings.mvTextures[i] = mpBlackTexture;
			bindings.mvSamplers[i] = mpDefaultSampler;
		}
		for(size_t i=0; i<pFragmentStage->mvSamplers.size(); ++i)
		{
			const cShaderSamplerNVRHI &sampler = pFragmentStage->mvSamplers[i];
			eTextureType type = eTextureType_2D;
			nvrhi::ITexture *pDefault = mpBlackTexture;
			switch(sampler.mType)
			{
			case eShaderSamplerNVRHI_1D:		type = eTextureType_1D; break;
			case eShaderSamplerNVRHI_Rect:		type = eTextureType_Rect; break;
			case eShaderSamplerNVRHI_CubeMap:	type = eTextureType_CubeMap; pDefault = mpBlackCube; break;
			case eShaderSamplerNVRHI_3D:		type = eTextureType_3D; pDefault = mpBlackVolume; break;
			case eShaderSamplerNVRHI_Shadow:	pDefault = mpWhiteDepth; break;
			default: break;
			}

			// The names of the shaders without a program end with the unit.
			const int lUnit = pProgram ? pProgram->GetSamplerUnits()[i] : sampler.msName.back() - '0';
			cTextureNVRHI *pTexture = lUnit >= 0 && lUnit < kMaxTextureUnits ? mvUnits[lUnit].mvBound[type] : NULL;
			nvrhi::ITexture *pData = pTexture ? pTexture->GetCurrentTexture() : NULL;

			const bool bShadow = sampler.mType == eShaderSamplerNVRHI_Shadow;
			if(pData && bShadow != (pTexture->GetCompareMode() == eTextureCompareMode_RToTexture)) pData = NULL;
			// Reading from the current target is undefined in OpenGL and not possible here.
			const nvrhi::FramebufferDesc &targets = mpCurrentTarget->getDesc();
			if(pData && targets.depthAttachment.texture == pData) pData = NULL;
			for(const nvrhi::FramebufferAttachment &color : targets.colorAttachments) if(color.texture == pData) pData = NULL;

			bindings.mvTextures[sampler.mlSlot] = pData ? pData : pDefault;
			if(pData)			bindings.mvSamplers[sampler.mlSlot] = pTexture->GetSampler();
			else if(bShadow)	bindings.mvSamplers[sampler.mlSlot] = mpCompareSampler;
		}

		////////////////////////////////
		// Pipeline. States without effect must not lead to more pipelines.
		cPipelineState key;
		memcpy(&key, &mState, sizeof(key));
		key.mlPrimitive = (unsigned char)aType;
		key.mlVertexLayout = GetInputLayout(aArrays);
		key.mlTargetLayout = mlTargetLayout;
		const unsigned int lTargetMask = (1u << info.colorFormats.size()) - 1;
		key.mlAlphaTargets = (unsigned char)(mlAlphaTargets & lTargetMask);
		key.mlDrawTargets = (unsigned char)(mlDrawTargets & pFragmentStage->mlTargets & lTargetMask);
		key.mbAlphaTest = mState.mbAlphaTest && mFragmentState.mlAlphaFunc != eAlphaTestFunc_Always;
		key.mpVertexShader = pVertexStage->mpShader;
		if(info.colorFormats.empty())	key.mpFragmentShader = key.mbAlphaTest ? pFragmentStage->mpDepthAlphaTestShader : pFragmentStage->mpDepthShader;
		else							key.mpFragmentShader = key.mbAlphaTest ? pFragmentStage->mpAlphaTestShader : pFragmentStage->mpShader;
		if(!mbPolygonOffset) { key.mlDepthBias = 0; key.mfSlopeBias = 0; }
		if(!key.mbBlend) key.mlSrcColor = key.mlDestColor = key.mlSrcAlpha = key.mlDestAlpha = 0;
		const bool bHasDepth = info.depthFormat != nvrhi::Format::UNKNOWN;
		if(!bHasDepth) key.mbDepthTest = false;
		if(!bHasDepth || !nvrhi::getFormatInfo(info.depthFormat).hasStencil) key.mbStencil = false;
		if(!key.mbDepthTest) { key.mbDepthWrite = false; key.mlDepthFunc = 0; }
		if(!key.mbStencil)
		{
			key.mlStencilReadMask = key.mlStencilWriteMask = 0;
			memset(key.mvStencil, 0, sizeof(key.mvStencil));
		}

		nvrhi::GraphicsState state;
		state.pipeline = GetPipeline(key, info);
		if(state.pipeline == nullptr) return false;
		state.framebuffer = mpCurrentTarget;
		state.dynamicStencilRefValue = (uint8_t)mlStencilRef;

		// Row 0 is the bottom row.
		const float fX = (float)mvFrameBufferPos.x;
		const float fY = (float)((mvFrameBufferTotalSize.y - mvFrameBufferSize.y) - mvFrameBufferPos.y);
		state.viewport.addViewport(nvrhi::Viewport(fX, fX + mvFrameBufferSize.x, fY, fY + mvFrameBufferSize.y, 0.0f, 1.0f));
		state.viewport.addScissorRect(scissor);

		nvrhi::IBindingSet *pBindingSet = GetBindingSet(bindings);
		if(pBindingSet == NULL) return false;
		state.bindings = { pBindingSet };

		for(int i=0; i<eVertexAttributeNVRHI_LastEnum; ++i)
		{
			const cGeometrySlice &slice = aArrays.mvElements[i] ? aArrays.mvSlices[i] : mNullSlice;
			state.vertexBuffers.push_back(nvrhi::VertexBufferBinding().setBuffer(slice.mpBuffer).setSlot(i).setOffset(slice.mlOffset));
		}
		if(apIndices)
		{
			state.indexBuffer.buffer = apIndices->mpBuffer;
			state.indexBuffer.offset = (uint32_t)apIndices->mlOffset;
			state.indexBuffer.format = nvrhi::Format::R32_UINT;
		}

		mpCommandList->setGraphicsState(state);
		return true;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// VERTEX BUFFERS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::BindVertexArrays(cVertexBufferNVRHI *apBuffer, const cVertexArraysNVRHI &aArrays)
	{
		mpBoundBuffer = apBuffer;
		mBoundArrays = aArrays;
		mbBoundArraysOutdated = false;
	}

	void cLowLevelGraphicsNVRHI::OnVertexBufferChanged(cVertexBufferNVRHI *apBuffer)
	{
		if(mpBoundBuffer == apBuffer) mbBoundArraysOutdated = true;
	}

	void cLowLevelGraphicsNVRHI::OnVertexBufferDestroyed(cVertexBufferNVRHI *apBuffer)
	{
		if(mpBoundBuffer == apBuffer) BindVertexArrays(NULL, cVertexArraysNVRHI());
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawBoundArrays(eVertexBufferDrawType aType, const unsigned int *apIndices, int alCount)
	{
		const nvrhi::PrimitiveType type = cVertexBufferNVRHI::ConvertIndices(aType, apIndices, alCount, mvTempIndices);
		if(mvTempIndices.empty()) return;

		cGeometrySlice slice;
		const size_t lSize = sizeof(unsigned int) * mvTempIndices.size();
		memcpy(mpGeometryHeap->AllocTransient(lSize, slice), mvTempIndices.data(), lSize);
		DrawBoundArrays(type, slice, (int)mvTempIndices.size());
	}

	void cLowLevelGraphicsNVRHI::DrawBoundArrays(nvrhi::PrimitiveType aType, const cGeometrySlice &aIndices, int alCount)
	{
		if(mbBoundArraysOutdated && mpBoundBuffer) mpBoundBuffer->Bind();
		if(alCount <= 0 || !aIndices.IsValid() || mBoundArrays.mvElements[eVertexAttributeNVRHI_Position] == 0) return;
		if(PrepareDraw(aType, mBoundArrays, &aIndices)) mpCommandList->drawIndexed(nvrhi::DrawArguments().setVertexCount(alCount));
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// DRAWING
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawVertices(nvrhi::PrimitiveType aType, const float *apVertices, int alCount, tVtxBatchFlag aFlags,
												const unsigned int *apIndices, int alIndexCount)
	{
		if(alCount <= 0) return;
		cGeometrySlice slice;
		const size_t lSize = sizeof(float) * klBatchStride * alCount;
		memcpy(mpGeometryHeap->AllocTransient(lSize, slice), apVertices, lSize);

		cVertexArraysNVRHI arrays;
		arrays.mlStride = sizeof(float) * klBatchStride;
		auto pAdd = [&](int alAttribute, int alFirstFloat, int alElements)
		{
			cGeometrySlice part = slice;
			part.mlOffset += sizeof(float) * alFirstFloat;
			arrays.Set(alAttribute, part, alElements);
		};
		pAdd(eVertexAttributeNVRHI_Position, 0, 3);
		if(aFlags & eVtxBatchFlag_Color0)	pAdd(eVertexAttributeNVRHI_Color, 3, 4);
		if(aFlags & eVtxBatchFlag_Normal)	pAdd(eVertexAttributeNVRHI_Normal, 10, 3);
		// All units have the same coordinates.
		if(aFlags & eVtxBatchFlag_Texture0)	pAdd(eVertexAttributeNVRHI_TexCoord0, 7, 3);
		if(aFlags & eVtxBatchFlag_Texture1)	pAdd(eVertexAttributeNVRHI_TexCoord1, 7, 3);
		if(aFlags & eVtxBatchFlag_Texture2)	pAdd(eVertexAttributeNVRHI_TexCoord2, 7, 3);

		if(apIndices)
		{
			cGeometrySlice indices;
			const size_t lIndexSize = sizeof(unsigned int) * alIndexCount;
			memcpy(mpGeometryHeap->AllocTransient(lIndexSize, indices), apIndices, lIndexSize);
			if(PrepareDraw(aType, arrays, &indices)) mpCommandList->drawIndexed(nvrhi::DrawArguments().setVertexCount(alIndexCount));
		}
		else if(PrepareDraw(aType, arrays, NULL))
		{
			mpCommandList->draw(nvrhi::DrawArguments().setVertexCount(alCount));
		}
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawVertices(nvrhi::PrimitiveType aType, const cVertex *apVertices, int alCount)
	{
		std::vector<float> vData;
		vData.reserve((size_t)alCount * klBatchStride);
		for(int i=0; i<alCount; ++i)
		{
			const cVertex &vtx = apVertices[i];
			vData.insert(vData.end(), { vtx.pos.x, vtx.pos.y, vtx.pos.z, vtx.col.r, vtx.col.g, vtx.col.b, vtx.col.a,
										vtx.tex.x, vtx.tex.y, vtx.tex.z, 0, 0, 1 });
		}
		DrawVertices(aType, vData.data(), alCount, eVtxBatchFlag_Position | eVtxBatchFlag_Color0 | eVtxBatchFlag_Texture0);

		// The last values stay active in OpenGL.
		const cVertex &last = apVertices[alCount-1];
		SetColor(last.col);
		float *pCurrent = mVertexState.mvCurrentTexCoord[0];
		pCurrent[0] = last.tex.x; pCurrent[1] = last.tex.y; pCurrent[2] = last.tex.z; pCurrent[3] = 1;
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawTriangle(tVertexVec& avVtx)
	{
		DrawVertices(nvrhi::PrimitiveType::TriangleList, &avVtx[0], 3);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawQuad(const cVector3f &avPos,const cVector2f &avSize, const cColor& aColor)
	{
		DrawQuad(avPos, avSize, cVector2f(0,0), cVector2f(1,1), aColor);
	}

	void cLowLevelGraphicsNVRHI::DrawQuad(	const cVector3f &avPos,const cVector2f &avSize,
											const cVector2f &avMinTexCoord,const cVector2f &avMaxTexCoord,
											const cColor& aColor)
	{
		const cVector2f &vMin = avMinTexCoord, &vMax = avMaxTexCoord;
		const cVertex vVtx[4] = {
			cVertex(avPos, cVector3f(vMin.x, vMin.y, 0), aColor),
			cVertex(avPos + cVector3f(avSize.x, 0, 0), cVector3f(vMax.x, vMin.y, 0), aColor),
			cVertex(avPos + cVector3f(avSize.x, avSize.y, 0), cVector3f(vMax.x, vMax.y, 0), aColor),
			cVertex(avPos + cVector3f(0, avSize.y, 0), cVector3f(vMin.x, vMax.y, 0), aColor)
		};
		// A fan of four vertices has the same two triangles as a quad.
		DrawVertices(nvrhi::PrimitiveType::TriangleFan, vVtx, 4);
	}

	void cLowLevelGraphicsNVRHI::DrawQuad(	const cVector3f &avPos,const cVector2f &avSize,
											const cVector2f &avMinTexCoord0,const cVector2f &avMaxTexCoord0,
											const cVector2f &avMinTexCoord1,const cVector2f &avMaxTexCoord1,
											const cColor& aColor)
	{
		tVertexVec vVtx;
		tVector3fVec vExtra;
		for(int i=0; i<4; ++i)
		{
			const bool bRight = i == 1 || i == 2, bBottom = i >= 2;
			vVtx.push_back(cVertex(avPos + cVector3f(bRight ? avSize.x : 0, bBottom ? avSize.y : 0, 0),
									cVector3f(bRight ? avMaxTexCoord0.x : avMinTexCoord0.x, bBottom ? avMaxTexCoord0.y : avMinTexCoord0.y, 0), aColor));
			vExtra.push_back(cVector3f(bRight ? avMaxTexCoord1.x : avMinTexCoord1.x, bBottom ? avMaxTexCoord1.y : avMinTexCoord1.y, 0));
		}
		DrawQuadMultiTex(vVtx, vExtra);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawQuad(const tVertexVec &avVtx)
	{
		DrawVertices(nvrhi::PrimitiveType::TriangleFan, &avVtx[0], 4);
	}

	void cLowLevelGraphicsNVRHI::DrawQuad(const tVertexVec &avVtx, const cColor aCol)
	{
		cVertex vVtx[4];
		for(int i=0; i<4; ++i) { vVtx[i] = avVtx[i]; vVtx[i].col = aCol; }
		DrawVertices(nvrhi::PrimitiveType::TriangleFan, vVtx, 4);
	}

	void cLowLevelGraphicsNVRHI::DrawQuad(const tVertexVec &avVtx,const float afZ)
	{
		cVertex vVtx[4];
		for(int i=0; i<4; ++i) { vVtx[i] = avVtx[i]; vVtx[i].tex.z = afZ; }
		DrawVertices(nvrhi::PrimitiveType::TriangleFan, vVtx, 4);
	}

	void cLowLevelGraphicsNVRHI::DrawQuad(const tVertexVec &avVtx,const float afZ,const cColor &aCol)
	{
		cVertex vVtx[4];
		for(int i=0; i<4; ++i) { vVtx[i] = avVtx[i]; vVtx[i].tex.z = afZ; vVtx[i].col = aCol; }
		DrawVertices(nvrhi::PrimitiveType::TriangleFan, vVtx, 4);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawQuadMultiTex(const tVertexVec &avVtx,const tVector3fVec &avExtraUvs)
	{
		cVertexArraysNVRHI arrays;
		cGeometrySlice slice;
		auto pAdd = [&](int alAttribute, int alElements)
		{
			float *pData = (float*)mpGeometryHeap->AllocTransient(sizeof(float)*alElements*4, slice);
			arrays.Set(alAttribute, slice, alElements);
			return pData;
		};

		float *pPos = pAdd(eVertexAttributeNVRHI_Position, 3);
		float *pColor = pAdd(eVertexAttributeNVRHI_Color, 4);
		for(int i=0; i<4; ++i)
		{
			const cVertex &vtx = avVtx[i];
			pPos[i*3] = vtx.pos.x; pPos[i*3+1] = vtx.pos.y; pPos[i*3+2] = vtx.pos.z;
			pColor[i*4] = vtx.col.r; pColor[i*4+1] = vtx.col.g; pColor[i*4+2] = vtx.col.b; pColor[i*4+3] = vtx.col.a;
		}

		const int lUnits = std::min(1 + (int)avExtraUvs.size()/4, klFixedUnitsNVRHI);
		for(int lUnit=0; lUnit<lUnits; ++lUnit)
		{
			float *pTex = pAdd(eVertexAttributeNVRHI_TexCoord0 + lUnit, 3);
			float *pCurrent = mVertexState.mvCurrentTexCoord[lUnit];
			for(int i=0; i<4; ++i)
			{
				const cVector3f &vUv = lUnit == 0 ? avVtx[i].tex : avExtraUvs[(lUnit-1)*4 + i];
				pTex[i*3] = pCurrent[0] = vUv.x;
				pTex[i*3+1] = pCurrent[1] = vUv.y;
				pTex[i*3+2] = pCurrent[2] = vUv.z;
			}
			pCurrent[3] = 1;
		}

		if(PrepareDraw(nvrhi::PrimitiveType::TriangleFan, arrays, NULL)) mpCommandList->draw(nvrhi::DrawArguments().setVertexCount(4));
		SetColor(avVtx[3].col);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawLines(nvrhi::PrimitiveType aType, const std::vector<cVector3f> &avPoints, const cColor &aCol)
	{
		SetColor(aCol);
		std::vector<float> vData(avPoints.size() * klBatchStride, 0.0f);
		for(size_t i=0; i<avPoints.size(); ++i)
		{
			vData[i*klBatchStride] = avPoints[i].x;
			vData[i*klBatchStride+1] = avPoints[i].y;
			vData[i*klBatchStride+2] = avPoints[i].z;
		}
		DrawVertices(aType, vData.data(), (int)avPoints.size(), eVtxBatchFlag_Position);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawLine(const cVector3f& avBegin, const cVector3f& avEnd, cColor aCol)
	{
		DrawLines(nvrhi::PrimitiveType::LineList, {avBegin, avEnd}, aCol);
	}

	void cLowLevelGraphicsNVRHI::DrawLine(const cVector3f& avBegin, const cColor& aBeginCol, const cVector3f& avEnd, const cColor& aEndCol)
	{
		const float vData[klBatchStride*2] = {
			avBegin.x, avBegin.y, avBegin.z, aBeginCol.r, aBeginCol.g, aBeginCol.b, aBeginCol.a, 0,0,0, 0,0,1,
			avEnd.x, avEnd.y, avEnd.z, aEndCol.r, aEndCol.g, aEndCol.b, aEndCol.a, 0,0,0, 0,0,1
		};
		DrawVertices(nvrhi::PrimitiveType::LineList, vData, 2, eVtxBatchFlag_Position | eVtxBatchFlag_Color0);
		SetColor(aEndCol);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawBoxMinMax(const cVector3f& avMin, const cVector3f& avMax, cColor aCol)
	{
		// The corners are numbered with one bit per axis, a line connects two that differ in one bit.
		std::vector<cVector3f> vPoints;
		auto pCorner = [&](int alCorner)
		{
			return cVector3f((alCorner & 1) ? avMax.x : avMin.x, (alCorner & 2) ? avMax.y : avMin.y, (alCorner & 4) ? avMax.z : avMin.z);
		};
		for(int lCorner=0; lCorner<8; ++lCorner)
			for(int lAxis=1; lAxis<8; lAxis*=2)
			{
				if(lCorner & lAxis) continue;
				vPoints.push_back(pCorner(lCorner));
				vPoints.push_back(pCorner(lCorner | lAxis));
			}
		DrawLines(nvrhi::PrimitiveType::LineList, vPoints, aCol);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawCircle(int alAxis, const cVector3f& avPos, float afRadius, const cColor &aCol)
	{
		std::vector<cVector3f> vPoints;
		for(int i=0; i<=32; ++i)
		{
			const float fAngle = k2Pif * (float)i / 32.0f;
			const float fSin = std::sin(fAngle)*afRadius, fCos = std::cos(fAngle)*afRadius;
			if(alAxis == 0)			vPoints.push_back(avPos + cVector3f(0, fSin, fCos));
			else if(alAxis == 1)	vPoints.push_back(avPos + cVector3f(fCos, 0, fSin));
			else					vPoints.push_back(avPos + cVector3f(fCos, fSin, 0));
		}
		DrawLines(nvrhi::PrimitiveType::LineStrip, vPoints, aCol);
	}

	void cLowLevelGraphicsNVRHI::DrawSphere(const cVector3f& avPos, float afRadius, cColor aCol)
	{
		for(int i=0; i<3; ++i) DrawCircle(i, avPos, afRadius, aCol);
	}

	void cLowLevelGraphicsNVRHI::DrawSphere(const cVector3f& avPos, float afRadius, cColor aColX, cColor aColY, cColor aColZ)
	{
		SetTexture(0,NULL);
		SetBlendActive(false);
		DrawCircle(0, avPos, afRadius, aColX);
		DrawCircle(1, avPos, afRadius, aColY);
		DrawCircle(2, avPos, afRadius, aColZ);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawLineQuad(const cRect2f& aRect, float afZ, cColor aCol)
	{
		DrawLineQuad(cVector3f(aRect.x, aRect.y, afZ), cVector2f(aRect.w, aRect.h), aCol);
	}

	void cLowLevelGraphicsNVRHI::DrawLineQuad(const cVector3f &avPos,const cVector2f &avSize, cColor aCol)
	{
		DrawLines(nvrhi::PrimitiveType::LineStrip, {
			avPos, avPos + cVector3f(avSize.x, 0, 0), avPos + cVector3f(avSize.x, avSize.y, 0), avPos + cVector3f(0, avSize.y, 0), avPos}, aCol);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::DrawClear(bool abColor, bool abStencil)
	{
		// Use the normal drawing with everything switched off but the masks.
		const cPipelineState oldState = mState;
		const cVertexStateNVRHI oldVertexState = mVertexState;
		const cVector2l vOldPos = mvFrameBufferPos, vOldSize = mvFrameBufferSize;
		const int lOldRef = mlStencilRef;
		cGpuProgramNVRHI *pOldProgram = mpProgram;
		cTextureNVRHI *vOldTextures[klFixedUnitsNVRHI];
		for(int i=0; i<klFixedUnitsNVRHI; ++i)
		{
			vOldTextures[i] = mvUnits[i].mpEnabled;
			mvUnits[i].mpEnabled = NULL;
		}

		mpProgram = NULL;
		mVertexState.mlClipPlaneMask = 0;
		mvFrameBufferPos = cVector2l(0,0);
		mvFrameBufferSize = mvFrameBufferTotalSize;
		mState.mbBlend = mState.mbDepthTest = mState.mbAlphaTest = mState.mbCull = false;
		if(!abColor) mState.mlColorMask = 0;
		mState.mbStencil = abStencil;
		mState.mlStencilReadMask = 0xFF;
		for(cStencilFace &face : mState.mvStencil)
			face = { eStencilFunc_Always, eStencilOp_Replace, eStencilOp_Replace, eStencilOp_Replace };
		mlStencilRef = mlClearStencil & 0xFF;
		mvModelView.push_back(gIdentityNVRHI);
		mvProjection.push_back(gIdentityNVRHI);

		DrawLines(nvrhi::PrimitiveType::TriangleFan,
					{cVector3f(-1,-1,0), cVector3f(1,-1,0), cVector3f(1,1,0), cVector3f(-1,1,0)}, mClearColor);

		mvModelView.pop_back();
		mvProjection.pop_back();
		mState = oldState;
		mVertexState = oldVertexState;
		mvFrameBufferPos = vOldPos;
		mvFrameBufferSize = vOldSize;
		mlStencilRef = lOldRef;
		mpProgram = pOldProgram;
		for(int i=0; i<klFixedUnitsNVRHI; ++i) mvUnits[i].mpEnabled = vOldTextures[i];
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// VERTEX BATCHING
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::AddBatchVertex(const cVector3f &avPos, const cColor &aCol, const cVector3f &avTex, const cVector3f &avNormal)
	{
		mvBatchVertices.insert(mvBatchVertices.end(), { avPos.x, avPos.y, avPos.z, aCol.r, aCol.g, aCol.b, aCol.a,
														avTex.x, avTex.y, avTex.z, avNormal.x, avNormal.y, avNormal.z });
	}

	void cLowLevelGraphicsNVRHI::AddVertexToBatch(const cVertex *apVtx)
	{
		AddBatchVertex(apVtx->pos, apVtx->col, apVtx->tex, apVtx->norm);
	}

	void cLowLevelGraphicsNVRHI::AddVertexToBatch(const cVertex *apVtx, const cVector3f* avTransform)
	{
		AddBatchVertex(apVtx->pos + *avTransform, apVtx->col, apVtx->tex, apVtx->norm);
	}

	void cLowLevelGraphicsNVRHI::AddVertexToBatch_Size2D(const cVertex *apVtx, const cVector3f* avTransform,
															const cColor* apCol,const float& mfW, const float& mfH)
	{
		AddBatchVertex(cVector3f(avTransform->x + mfW, avTransform->y + mfH, avTransform->z), *apCol, apVtx->tex, cVector3f(0,0,1));
	}

	void cLowLevelGraphicsNVRHI::AddVertexToBatch_Raw(const cVector3f& avPos, const cColor &aColor, const cVector3f& avTex)
	{
		AddBatchVertex(avPos, aColor, avTex, cVector3f(0,0,1));
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::FlushTriBatch(tVtxBatchFlag aTypeFlags, bool abAutoClear)
	{
		FlushBatch(eVertexBufferDrawType_Tri, aTypeFlags, abAutoClear);
	}

	void cLowLevelGraphicsNVRHI::FlushQuadBatch(tVtxBatchFlag aTypeFlags, bool abAutoClear)
	{
		FlushBatch(eVertexBufferDrawType_Quad, aTypeFlags, abAutoClear);
	}

	void cLowLevelGraphicsNVRHI::FlushBatch(eVertexBufferDrawType aType, tVtxBatchFlag aFlags, bool abAutoClear)
	{
		const nvrhi::PrimitiveType type = cVertexBufferNVRHI::ConvertIndices(aType, mvBatchIndices.data(), (int)mvBatchIndices.size(), mvTempIndices);
		if(!mvTempIndices.empty())
			DrawVertices(type, mvBatchVertices.data(), (int)mvBatchVertices.size()/klBatchStride, aFlags, mvTempIndices.data(), (int)mvTempIndices.size());
		if(abAutoClear) ClearBatch();
	}

	void cLowLevelGraphicsNVRHI::ClearBatch()
	{
		mvBatchVertices.clear();
		mvBatchIndices.clear();
	}

	//-----------------------------------------------------------------------

}
