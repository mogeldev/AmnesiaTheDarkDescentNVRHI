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

#ifndef HPL_TEXTURE_NVRHI_H
#define HPL_TEXTURE_NVRHI_H

#include "graphics/Texture.h"

#include <nvrhi/nvrhi.h>

#include <vector>

namespace hpl {

	class cBitmapData;
	class cLowLevelGraphicsNVRHI;

	class cTextureNVRHI : public iTexture
	{
	public:
		cTextureNVRHI(const tString &asName, eTextureType aType, eTextureUsage aUsage, cLowLevelGraphicsNVRHI *apGraphics);
		~cTextureNVRHI();

		bool CreateFromBitmap(cBitmap* pBmp);
		bool CreateAnimFromBitmapVec(std::vector<cBitmap*> *avBitmaps);
		bool CreateCubeFromBitmapVec(std::vector<cBitmap*> *avBitmaps);
		bool CreateFromRawData(const cVector3l &avSize, ePixelFormat aPixelFormat, unsigned char *apData);

		void SetRawData(int alLevel, const cVector3l& avOffset, const cVector3l& avSize,
						ePixelFormat aPixelFormat, void *apData);

		void SetFilter(eTextureFilter aFilter);
		void SetAnisotropyDegree(float afX);

		void SetWrapS(eTextureWrap aMode);
		void SetWrapT(eTextureWrap aMode);
		void SetWrapR(eTextureWrap aMode);
		void SetWrapSTR(eTextureWrap aMode);

		void SetCompareMode(eTextureCompareMode aMode);
		void SetCompareFunc(eTextureCompareFunc aFunc);

		/** Render targets only have one level here. */
		void AutoGenerateMipmaps(){}

		void Update(float afTimeStep);
		bool HasAnimation(){ return mvFrames.size() > 1; }
		void NextFrame();
		void PrevFrame();
		float GetT();
		float GetTimeCount(){ return mfTimeCount; }
		void SetTimeCount(float afX){ mfTimeCount = afX; }
		int GetCurrentLowlevelHandle(){ return 0; }

		///// NVRHI Specific ////////////////////////////

		/** The picture to show now, NULL if there is no data yet. */
		nvrhi::ITexture* GetCurrentTexture();
		nvrhi::ISampler* GetSampler();
		/** Without alpha it always has to be 1, but there are no such formats on the GPU. */
		bool HasAlpha() const { return mPixelFormat != ePixelFormat_RGB && mPixelFormat != ePixelFormat_BGR && mPixelFormat != ePixelFormat_RGB16 &&
										mPixelFormat != ePixelFormat_RGB32; }

	private:
		typedef std::vector<unsigned char> tPixels;

		/** Four channels per pixel, 8 bit or float */
		static tPixels ConvertPixels(const void *apSrc, ePixelFormat aFormat, size_t alPixels);
		static nvrhi::Format GetFormat(ePixelFormat aFormat, bool abHasData);

		/** \param apFaces The first level of every side, the others follow it. */
		bool CreateFrame(size_t alFrame, const std::vector<cBitmapData*> &avFaces, int alMipMaps,
						const cVector3l &avSize, ePixelFormat aFormat);
		bool CreateFrameFromBitmap(size_t alFrame, cBitmap *apBmp);
		nvrhi::TextureHandle CreateTexture(const cVector3l &avSize, nvrhi::Format aFormat, int alMipLevels);
		static void HalvePixels(tPixels &avPixels, cVector3l &avSize);

		void OnDataCreated();
		void AdvanceFrame(float afStep, bool abForward);

		cLowLevelGraphicsNVRHI *mpGraphics;

		std::vector<nvrhi::TextureHandle> mvFrames;
		nvrhi::SamplerHandle mpSampler;
		/** What is really used, new data turns nearest off again. */
		eTextureFilter mActiveFilter;

		float mfTimeCount;
		float mfTimeDir;
	};

};
#endif // HPL_TEXTURE_NVRHI_H
