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

#include "TextureNVRHI.h"

#include "LowLevelGraphicsNVRHI.h"

#include "graphics/Bitmap.h"
#include "math/Math.h"
#include "system/LowLevelSystem.h"

#include <algorithm>
#include <cstring>

namespace hpl {

	static int GetMipLevelNum(int alWidth, int alHeight)
	{
		int lLevels = 1;
		for(int lSize = std::max(alWidth, alHeight); lSize > 1; lSize /= 2) ++lLevels;
		return lLevels;
	}

	static cVector3l GetNextLevelSize(const cVector3l &avSize)
	{
		return cVector3l(std::max(avSize.x/2, 1), std::max(avSize.y/2, 1), std::max(avSize.z/2, 1));
	}

	//////////////////////////////////////////////////////////////////////////
	// CONSTRUCTORS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cTextureNVRHI::cTextureNVRHI(const tString &asName, eTextureType aType, eTextureUsage aUsage, cLowLevelGraphicsNVRHI *apGraphics)
		: iTexture(asName, _W(""), aType, aUsage, apGraphics)
	{
		mpGraphics = apGraphics;
		mActiveFilter = eTextureFilter_Bilinear;
		mfTimeCount = 0;
		mfTimeDir = 1;
	}

	//-----------------------------------------------------------------------

	cTextureNVRHI::~cTextureNVRHI()
	{
		mpGraphics->OnTextureDestroyed(this);
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PUBLIC METHODS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	bool cTextureNVRHI::CreateFromBitmap(cBitmap* pBmp)
	{
		if(mvFrames.empty()) mvFrames.resize(1);
		return CreateFrameFromBitmap(0, pBmp);
	}

	//-----------------------------------------------------------------------

	bool cTextureNVRHI::CreateAnimFromBitmapVec(std::vector<cBitmap*> *avBitmaps)
	{
		mvFrames.assign(avBitmaps->size(), nullptr);
		for(size_t i=0; i<mvFrames.size(); ++i)
			if(!CreateFrameFromBitmap(i, (*avBitmaps)[i])) return false;
		return true;
	}

	//-----------------------------------------------------------------------

	bool cTextureNVRHI::CreateCubeFromBitmapVec(std::vector<cBitmap*> *avBitmaps)
	{
		if(mUsage == eTextureUsage_RenderTarget || mType != eTextureType_CubeMap) return false;

		if(avBitmaps->size() < 6)
		{
			Error("Only %d bitmaps supplied for creation of cube map, 6 needed.\n", (int)avBitmaps->size());
			return false;
		}

		std::vector<cBitmapData*> vFaces;
		cBitmap *pFirst = (*avBitmaps)[0];
		for(int i=0; i<6; ++i)
		{
			cBitmap *pBmp = (*avBitmaps)[i];
			if(pBmp->GetWidth() != pFirst->GetWidth() || pBmp->GetHeight() != pFirst->GetHeight() ||
				pBmp->GetPixelFormat() != pFirst->GetPixelFormat() || pBmp->GetNumOfMipMaps() != pFirst->GetNumOfMipMaps())
			{
				Error("The sides of the cube map '%s' are different\n", msName.c_str());
				return false;
			}
			vFaces.push_back(pBmp->GetData(0,0));
		}

		mvFrames.assign(1, nullptr);
		return CreateFrame(0, vFaces, pFirst->GetNumOfMipMaps(), pFirst->GetSize(), pFirst->GetPixelFormat());
	}

	//-----------------------------------------------------------------------

	bool cTextureNVRHI::CreateFromRawData(const cVector3l &avSize, ePixelFormat aPixelFormat, unsigned char *apData)
	{
		mvSize = cVector3l(std::max(avSize.x, 1), std::max(avSize.y, 1), std::max(avSize.z, 1));
		mPixelFormat = aPixelFormat;
		mbIsCompressed = false;

		const nvrhi::Format format = GetFormat(aPixelFormat, apData != NULL);
		if(format == nvrhi::Format::UNKNOWN || PixelFormatIsCompressed(aPixelFormat) || (mType == eTextureType_CubeMap && apData))
		{
			Error("Could not create the texture '%s', the format is not supported\n", msName.c_str());
			return false;
		}

		tPixels vPixels;
		int lLevels = 1;
		if(apData)
		{
			if(PixelFormatIsDepth(aPixelFormat)) return false;
			vPixels = ConvertPixels(apData, aPixelFormat, (size_t)mvSize.x * mvSize.y * mvSize.z);
			if(mbUseMipMaps && format == nvrhi::Format::RGBA8_UNORM && (mType == eTextureType_1D || mType == eTextureType_2D))
				lLevels = GetMipLevelNum(mvSize.x, mvSize.y);
		}
		if(lLevels == 1) mbUseMipMaps = false;

		mvFrames.assign(1, CreateTexture(mvSize, format, lLevels));
		if(!mvFrames[0]) return false;

		nvrhi::ICommandList *pCommandList = mpGraphics->GetCommandList();
		if(apData)
		{
			const size_t lPixelSize = format == nvrhi::Format::RGBA8_UNORM ? 4 : 16;
			cVector3l vSize = mvSize;
			for(int i=0; i<lLevels; ++i)
			{
				if(i > 0) HalvePixels(vPixels, vSize);
				const size_t lPitch = lPixelSize * vSize.x;
				pCommandList->writeTexture(mvFrames[0], 0, i, vPixels.data(), lPitch, lPitch * vSize.y);
				mpGraphics->OnUpload(lPitch * vSize.y * vSize.z);
			}
		}
		else if(PixelFormatIsDepth(aPixelFormat))
		{
			pCommandList->clearDepthStencilTexture(mvFrames[0], nvrhi::AllSubresources, true, 1.0f, false, 0);
		}
		else if(mUsage == eTextureUsage_RenderTarget)
		{
			pCommandList->clearTextureFloat(mvFrames[0], nvrhi::AllSubresources, nvrhi::Color(0, 0, 0, HasAlpha() ? 0.0f : 1.0f));
		}

		mlMemorySize += mvSize.x * mvSize.y * mvSize.z * GetBytesPerPixel(aPixelFormat);
		OnDataCreated();
		return true;
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::SetRawData(int alLevel, const cVector3l& avOffset, const cVector3l& avSize,
									ePixelFormat aPixelFormat, void *apData)
	{
		nvrhi::ITexture *pTexture = mvFrames.empty() ? NULL : mvFrames[0].Get();
		if(pTexture == NULL || apData == NULL) return;
		// The data is always 8 bit here, even if the format says something else.
		if(PixelFormatIsFloatingPoint(aPixelFormat) || PixelFormatIsDepth(aPixelFormat) || PixelFormatIsCompressed(aPixelFormat)) return;

		const nvrhi::TextureDesc &texDesc = pTexture->getDesc();
		if(texDesc.format != nvrhi::Format::RGBA8_UNORM || alLevel >= (int)texDesc.mipLevels) return;

		const int lW = std::max(avSize.x, 1), lH = std::max(avSize.y, 1), lD = std::max(avSize.z, 1);
		const int lLevelW = std::max((int)texDesc.width >> alLevel, 1), lLevelH = std::max((int)texDesc.height >> alLevel, 1);
		const int lLevelD = std::max((int)texDesc.depth >> alLevel, 1);
		if(avOffset.x < 0 || avOffset.y < 0 || avOffset.z < 0 ||
			avOffset.x + lW > lLevelW || avOffset.y + lH > lLevelH || avOffset.z + lD > lLevelD) return;

		tPixels vPixels = ConvertPixels(apData, aPixelFormat, (size_t)lW * lH * lD);
		nvrhi::ICommandList *pCommandList = mpGraphics->GetCommandList();
		if(lW == lLevelW && lH == lLevelH && lD == lLevelD)
		{
			pCommandList->writeTexture(pTexture, 0, alLevel, vPixels.data(), (size_t)lW*4, (size_t)lW*lH*4);
			mpGraphics->OnUpload(vPixels.size());
			return;
		}

		// Only whole levels can be written directly.
		nvrhi::TextureDesc desc;
		desc.width = lW;
		desc.height = lH;
		desc.depth = lD;
		if(lD > 1) desc.dimension = nvrhi::TextureDimension::Texture3D;
		desc.format = nvrhi::Format::RGBA8_UNORM;
		desc.debugName = "Texture update";
		nvrhi::IDevice *pDevice = mpGraphics->GetDevice();
		nvrhi::StagingTextureHandle pStaging = pDevice->createStagingTexture(desc, nvrhi::CpuAccessMode::Write);
		if(!pStaging) return;
		for(int z=0; z<lD; ++z)
		{
			nvrhi::TextureSlice slice;
			slice.z = z;
			slice.depth = 1;
			size_t lPitch = 0;
			unsigned char *pDest = (unsigned char*)pDevice->mapStagingTexture(pStaging, slice, nvrhi::CpuAccessMode::Write, &lPitch);
			if(pDest == NULL) return;
			for(int y=0; y<lH; ++y) memcpy(pDest + lPitch*y, &vPixels[((size_t)z*lH + y)*lW*4], (size_t)lW*4);
			pDevice->unmapStagingTexture(pStaging);
		}

		nvrhi::TextureSlice srcSlice, destSlice;
		srcSlice.width = destSlice.width = lW;
		srcSlice.height = destSlice.height = lH;
		srcSlice.depth = destSlice.depth = lD;
		destSlice.x = avOffset.x;
		destSlice.y = avOffset.y;
		destSlice.z = avOffset.z;
		destSlice.mipLevel = alLevel;
		pCommandList->copyTexture(pTexture, destSlice, pStaging, srcSlice);
		mpGraphics->OnUpload(vPixels.size());
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::SetFilter(eTextureFilter aFilter)
	{
		if(mFilter == aFilter) return;
		mFilter = aFilter;
		if(mvFrames.empty()) return;
		mActiveFilter = aFilter;
		mpSampler = nullptr;
	}

	void cTextureNVRHI::SetAnisotropyDegree(float afX)
	{
		if(mvFrames.empty() || afX < 1.0f || afX > (float)mpGraphics->GetCaps(eGraphicCaps_MaxAnisotropicFiltering)) return;
		mfAnisotropyDegree = afX;
		mpSampler = nullptr;
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::SetWrapS(eTextureWrap aMode)
	{
		if(mType == eTextureType_Rect) return; //Rect only has one mode! (clamp to edge)
		mWrapS = aMode;
		mpSampler = nullptr;
	}

	void cTextureNVRHI::SetWrapT(eTextureWrap aMode)
	{
		if(mType == eTextureType_Rect) return;
		mWrapT = aMode;
		mpSampler = nullptr;
	}

	void cTextureNVRHI::SetWrapR(eTextureWrap aMode)
	{
		if(mType == eTextureType_Rect) return;
		mWrapR = aMode;
		mpSampler = nullptr;
	}

	void cTextureNVRHI::SetWrapSTR(eTextureWrap aMode)
	{
		SetWrapS(aMode);
		SetWrapT(aMode);
		SetWrapR(aMode);
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::SetCompareMode(eTextureCompareMode aMode)
	{
		mCompareMode = aMode;
		mpSampler = nullptr;
	}

	void cTextureNVRHI::SetCompareFunc(eTextureCompareFunc aFunc)
	{
		mCompareFunc = aFunc;
		mpSampler = nullptr;
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::Update(float afTimeStep)
	{
		if(mvFrames.size() > 1) AdvanceFrame(afTimeStep * (1.0f/mfFrameTime) * mfTimeDir, mfTimeDir > 0);
	}

	void cTextureNVRHI::NextFrame()
	{
		AdvanceFrame(mfTimeDir, mfTimeDir > 0);
	}

	void cTextureNVRHI::PrevFrame()
	{
		AdvanceFrame(-mfTimeDir, mfTimeDir < 0);
	}

	float cTextureNVRHI::GetT()
	{
		return cMath::Modulus(mfTimeCount, 1.0f);
	}

	//-----------------------------------------------------------------------

	nvrhi::ITexture* cTextureNVRHI::GetCurrentTexture()
	{
		if(mvFrames.empty()) return NULL;
		if(mvFrames.size() == 1) return mvFrames[0];
		return mvFrames[std::min(std::max((int)mfTimeCount, 0), (int)mvFrames.size()-1)];
	}

	//-----------------------------------------------------------------------

	nvrhi::ISampler* cTextureNVRHI::GetSampler()
	{
		if(mpSampler) return mpSampler;

		auto pConvert = [this](eTextureWrap aMode)
		{
			if(mType == eTextureType_Rect) return nvrhi::SamplerAddressMode::ClampToEdge;
			switch(aMode)
			{
			case eTextureWrap_Repeat:			return nvrhi::SamplerAddressMode::Repeat;
			case eTextureWrap_ClampToBorder:	return nvrhi::SamplerAddressMode::ClampToBorder;
			// GL_CLAMP blends with the border color at the edge, Vulkan has no such mode.
			default:							return nvrhi::SamplerAddressMode::ClampToEdge;
			}
		};

		nvrhi::SamplerDesc desc;
		desc.addressU = pConvert(mWrapS);
		desc.addressV = pConvert(mWrapT);
		desc.addressW = pConvert(mWrapR);
		desc.borderColor = nvrhi::Color(0.0f);
		desc.minFilter = desc.magFilter = mActiveFilter != eTextureFilter_Nearest;
		desc.mipFilter = mActiveFilter == eTextureFilter_Trilinear;
		desc.maxAnisotropy = mType == eTextureType_Rect ? 1.0f : mfAnisotropyDegree;
		if(mCompareMode == eTextureCompareMode_RToTexture) desc.reductionType = nvrhi::SamplerReductionType::Comparison;
		mpSampler = mpGraphics->GetCachedSampler(desc);
		return mpSampler;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PRIVATE METHODS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	nvrhi::Format cTextureNVRHI::GetFormat(ePixelFormat aFormat, bool abHasData)
	{
		switch(aFormat)
		{
		case ePixelFormat_DXT1:		return nvrhi::Format::BC1_UNORM;
		case ePixelFormat_DXT3:		return nvrhi::Format::BC2_UNORM;
		case ePixelFormat_DXT5:		return nvrhi::Format::BC3_UNORM;
		case ePixelFormat_Depth16:	return nvrhi::Format::D16;
		case ePixelFormat_Depth24:
		case ePixelFormat_Depth32:	return nvrhi::Format::D32;
		case ePixelFormat_Alpha16:
		case ePixelFormat_Luminance16:
		case ePixelFormat_LuminanceAlpha16:
		case ePixelFormat_RGB16:
		// The engine gives 32 bit floats for these formats too.
		case ePixelFormat_RGBA16:	return abHasData ? nvrhi::Format::RGBA32_FLOAT : nvrhi::Format::RGBA16_FLOAT;
		case ePixelFormat_Alpha32:
		case ePixelFormat_Luminance32:
		case ePixelFormat_LuminanceAlpha32:
		case ePixelFormat_RGB32:
		case ePixelFormat_RGBA32:	return nvrhi::Format::RGBA32_FLOAT;
		case ePixelFormat_Alpha:
		case ePixelFormat_Luminance:
		case ePixelFormat_LuminanceAlpha:
		case ePixelFormat_RGB:
		case ePixelFormat_RGBA:
		case ePixelFormat_BGR:
		case ePixelFormat_BGRA:		return nvrhi::Format::RGBA8_UNORM;
		default:					return nvrhi::Format::UNKNOWN;
		}
	}

	//-----------------------------------------------------------------------

	template<class T> static void ExpandPixels(const T *apSrc, T *apDest, size_t alPixels, ePixelFormat aFormat, T aOne)
	{
		const int lStep = GetChannelsInPixelFormat(aFormat);
		for(size_t i=0; i<alPixels; ++i, apSrc += lStep, apDest += 4)
		{
			switch(aFormat)
			{
			case ePixelFormat_Alpha:
			case ePixelFormat_Alpha16:
			case ePixelFormat_Alpha32:
				apDest[0] = apDest[1] = apDest[2] = 0; apDest[3] = apSrc[0]; break;
			case ePixelFormat_Luminance:
			case ePixelFormat_Luminance16:
			case ePixelFormat_Luminance32:
				apDest[0] = apDest[1] = apDest[2] = apSrc[0]; apDest[3] = aOne; break;
			case ePixelFormat_LuminanceAlpha:
			case ePixelFormat_LuminanceAlpha16:
			case ePixelFormat_LuminanceAlpha32:
				apDest[0] = apDest[1] = apDest[2] = apSrc[0]; apDest[3] = apSrc[1]; break;
			case ePixelFormat_BGR:
				apDest[0] = apSrc[2]; apDest[1] = apSrc[1]; apDest[2] = apSrc[0]; apDest[3] = aOne; break;
			case ePixelFormat_BGRA:
				apDest[0] = apSrc[2]; apDest[1] = apSrc[1]; apDest[2] = apSrc[0]; apDest[3] = apSrc[3]; break;
			default:
				apDest[0] = apSrc[0]; apDest[1] = apSrc[1]; apDest[2] = apSrc[2]; apDest[3] = lStep == 4 ? apSrc[3] : aOne; break;
			}
		}
	}

	cTextureNVRHI::tPixels cTextureNVRHI::ConvertPixels(const void *apSrc, ePixelFormat aFormat, size_t alPixels)
	{
		tPixels vDest;
		if(PixelFormatIsFloatingPoint(aFormat))
		{
			vDest.resize(alPixels * 4 * sizeof(float));
			ExpandPixels<float>((const float*)apSrc, (float*)vDest.data(), alPixels, aFormat, 1.0f);
		}
		else
		{
			vDest.resize(alPixels * 4);
			if(aFormat == ePixelFormat_RGBA)	memcpy(vDest.data(), apSrc, vDest.size());
			else								ExpandPixels<unsigned char>((const unsigned char*)apSrc, vDest.data(), alPixels, aFormat, 255);
		}
		return vDest;
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::HalvePixels(tPixels &avPixels, cVector3l &avSize)
	{
		// Same rounding as gluBuild2DMipmaps
		const cVector3l vNew = GetNextLevelSize(avSize);
		const size_t lRow = (size_t)avSize.x * 4;
		const size_t lNextX = avSize.x > 1 ? 4 : 0, lNextY = avSize.y > 1 ? lRow : 0;
		unsigned char *pDest = avPixels.data();
		for(int y=0; y<vNew.y; ++y)
		{
			const unsigned char *pRow = avPixels.data() + (avSize.y > 1 ? lRow*2*y : 0);
			for(int x=0; x<vNew.x; ++x)
			{
				const unsigned char *pSrc = pRow + (avSize.x > 1 ? (size_t)x*8 : 0);
				unsigned char vPixel[4];
				for(int c=0; c<4; ++c)
					vPixel[c] = (unsigned char)((pSrc[c] + pSrc[c+lNextX] + pSrc[c+lNextY] + pSrc[c+lNextX+lNextY] + 2) >> 2);
				memcpy(pDest, vPixel, 4);
				pDest += 4;
			}
		}
		avSize = vNew;
	}

	//-----------------------------------------------------------------------

	bool cTextureNVRHI::CreateFrameFromBitmap(size_t alFrame, cBitmap *apBmp)
	{
		std::vector<cBitmapData*> vFaces;
		const int lFaces = mType == eTextureType_CubeMap ? 6 : 1;
		if(apBmp->GetNumOfImages() < lFaces)
		{
			Error("Bitmap has to few images (%d) to create cubmap texture '%s'\n", apBmp->GetNumOfImages(), msName.c_str());
			return false;
		}
		for(int i=0; i<lFaces; ++i) vFaces.push_back(apBmp->GetData(i,0));
		return CreateFrame(alFrame, vFaces, apBmp->GetNumOfMipMaps(), apBmp->GetSize(), apBmp->GetPixelFormat());
	}

	//-----------------------------------------------------------------------

	bool cTextureNVRHI::CreateFrame(size_t alFrame, const std::vector<cBitmapData*> &avFaces, int alMipMaps,
									const cVector3l &avSize, ePixelFormat aFormat)
	{
		if((!cMath::IsPow2(avSize.x) || !cMath::IsPow2(avSize.y)) && mType != eTextureType_Rect)
			Warning("Texture '%s' does not have a pow2 size!\n", msName.c_str());

		mPixelFormat = aFormat;
		mbIsCompressed = PixelFormatIsCompressed(aFormat);
		const nvrhi::Format format = GetFormat(aFormat, true);
		if(format == nvrhi::Format::UNKNOWN || PixelFormatIsDepth(aFormat))
		{
			Error("Could not create the texture '%s', the format is not supported\n", msName.c_str());
			return false;
		}
		const bool b8Bit = format == nvrhi::Format::RGBA8_UNORM;

		////////////////////////////////
		// Lower texture quality starts with a smaller level or makes the picture smaller.
		cVector3l vSize(std::max(avSize.x, 1), std::max(avSize.y, 1), std::max(avSize.z, 1));
		const int lStart = alMipMaps > 1 ? std::min((int)mlSizeDownScaleLevel, alMipMaps-1) : 0;
		for(int i=0; i<lStart; ++i) vSize = GetNextLevelSize(vSize);

		int lHalvings = 0;
		if(alMipMaps <= 1 && b8Bit && (mType == eTextureType_2D || mType == eTextureType_CubeMap) &&
			vSize.x > mvMinDownScaleSize.x && vSize.y > mvMinDownScaleSize.y)
		{
			cVector3l vNew = vSize;
			for(; lHalvings<(int)mlSizeDownScaleLevel; )
			{
				vNew = GetNextLevelSize(vNew);
				++lHalvings;
				if(vNew.x <= mvMinDownScaleSize.x || vNew.y <= mvMinDownScaleSize.y) break;
			}
		}
		mvSize = vSize;
		for(int i=0; i<lHalvings; ++i) mvSize = GetNextLevelSize(mvSize);

		////////////////////////////////
		// Number of levels
		int lLevels = 1;
		bool bGenerate = false;
		const int lMaxLevels = GetMipLevelNum(mvSize.x, mvSize.y);
		if(mbUseMipMaps && mType != eTextureType_Rect)
		{
			if(alMipMaps > 1)
			{
				lLevels = std::min(alMipMaps - lStart, lMaxLevels);
			}
			else if(b8Bit && mType != eTextureType_3D)
			{
				lLevels = lMaxLevels;
				bGenerate = true;
			}
			else mbUseMipMaps = false;
		}

		mvFrames[alFrame] = CreateTexture(mvSize, format, lLevels);
		if(!mvFrames[alFrame]) return false;

		////////////////////////////////
		// Upload
		nvrhi::ICommandList *pCommandList = mpGraphics->GetCommandList();
		const size_t lBlockSize = aFormat == ePixelFormat_DXT1 ? 8 : 16;
		for(size_t lFace=0; lFace<avFaces.size(); ++lFace)
		{
			tPixels vPixels;
			cVector3l vLevel = vSize;
			for(int i=0; i<lLevels; ++i)
			{
				const cBitmapData &data = avFaces[lFace][bGenerate ? 0 : lStart + i];
				const void *pData = NULL;
				size_t lPitch = 0, lRows = 0;
				if(mbIsCompressed)
				{
					if(i > 0) vLevel = GetNextLevelSize(vLevel);
					lPitch = (size_t)((vLevel.x+3)/4) * lBlockSize;
					lRows = (size_t)(vLevel.y+3)/4;
					if(data.mpData && (size_t)data.mlSize >= lPitch * lRows * vLevel.z) pData = data.mpData;
				}
				else
				{
					if(bGenerate && i > 0)
					{
						HalvePixels(vPixels, vLevel);
					}
					else
					{
						if(i > 0) vLevel = GetNextLevelSize(vLevel);
						const size_t lPixels = (size_t)vLevel.x * vLevel.y * vLevel.z;
						const size_t lSrcSize = lPixels * GetChannelsInPixelFormat(aFormat) * (b8Bit ? 1 : sizeof(float));
						vPixels.clear();
						if(data.mpData && (size_t)data.mlSize >= lSrcSize) vPixels = ConvertPixels(data.mpData, aFormat, lPixels);
						if(i == 0 && !vPixels.empty()) for(int j=0; j<lHalvings; ++j) HalvePixels(vPixels, vLevel);
					}
					lPitch = (size_t)vLevel.x * (b8Bit ? 4 : 16);
					lRows = vLevel.y;
					if(!vPixels.empty()) pData = vPixels.data();
				}
				if(pData == NULL)
				{
					Error("The data of the texture '%s' is too small\n", msName.c_str());
					mvFrames[alFrame] = nullptr;
					return false;
				}
				pCommandList->writeTexture(mvFrames[alFrame], (uint32_t)lFace, i, pData, lPitch, lPitch*lRows);
				mpGraphics->OnUpload(lPitch*lRows*vLevel.z);
				mlMemorySize += (int)(mbIsCompressed ? lPitch*lRows*vLevel.z :
										(size_t)vLevel.x * vLevel.y * vLevel.z * GetBytesPerPixel(aFormat));
			}
		}

		OnDataCreated();
		return true;
	}

	//-----------------------------------------------------------------------

	nvrhi::TextureHandle cTextureNVRHI::CreateTexture(const cVector3l &avSize, nvrhi::Format aFormat, int alMipLevels)
	{
		nvrhi::TextureDesc desc;
		desc.width = avSize.x;
		desc.height = avSize.y;
		desc.mipLevels = alMipLevels;
		desc.format = aFormat;
		desc.debugName = msName;
		desc.isRenderTarget = mUsage == eTextureUsage_RenderTarget;
		desc.initialState = nvrhi::ResourceStates::ShaderResource;
		desc.keepInitialState = true;
		if(mType == eTextureType_CubeMap)
		{
			desc.dimension = nvrhi::TextureDimension::TextureCube;
			desc.arraySize = 6;
		}
		else if(mType == eTextureType_3D)
		{
			desc.dimension = nvrhi::TextureDimension::Texture3D;
			desc.depth = avSize.z;
		}

		nvrhi::TextureHandle pTexture = mpGraphics->GetDevice()->createTexture(desc);
		if(!pTexture) Error("Could not create the texture '%s' (%d x %d)\n", msName.c_str(), avSize.x, avSize.y);
		return pTexture;
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::OnDataCreated()
	{
		mActiveFilter = mFilter == eTextureFilter_Bilinear ? eTextureFilter_Bilinear : eTextureFilter_Trilinear;
		mpSampler = nullptr;
	}

	//-----------------------------------------------------------------------

	void cTextureNVRHI::AdvanceFrame(float afStep, bool abForward)
	{
		mfTimeCount += afStep;

		const float fMax = (float)mvFrames.size();
		if(abForward)
		{
			if(mfTimeCount >= fMax)
			{
				if(mAnimMode == eTextureAnimMode_Loop)
				{
					mfTimeCount = 0;
				}
				else
				{
					mfTimeCount = fMax - 1.0f;
					mfTimeDir = -1.0f;
				}
			}
		}
		else if(mfTimeCount < 0)
		{
			mfTimeCount = 1;
			mfTimeDir = 1.0f;
		}
	}

	//-----------------------------------------------------------------------

}
