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

// Setup, creation of data, states and matrices. The drawing is in DrawNVRHI.cpp, everything
// about targets and the screen in TargetsNVRHI.cpp.

#include "LowLevelGraphicsNVRHI.h"

#include "FrameBufferNVRHI.h"
#include "OcclusionQueryNVRHI.h"
#include "TextureNVRHI.h"

#include "impl/CreateGraphicsNVRHI.h"
#include "impl/SDLFontData.h"
#include "system/LowLevelSystem.h"

#include <algorithm>
#include <cmath>

namespace hpl {

	//////////////////////////////////////////////////////////////////////////
	// MATRICES
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	const cMatrixNVRHI gIdentityNVRHI = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};

	cMatrixNVRHI MultiplyNVRHI(const cMatrixNVRHI &aA, const cMatrixNVRHI &aB)
	{
		cMatrixNVRHI result;
		for(int col=0; col<4; ++col)
			for(int row=0; row<4; ++row)
			{
				float v = 0.0f;
				for(int k=0; k<4; ++k) v += aA.m[k*4 + row] * aB.m[col*4 + k];
				result.m[col*4 + row] = v;
			}
		return result;
	}

	cMatrixNVRHI TransposeNVRHI(const cMatrixNVRHI &aA)
	{
		cMatrixNVRHI result;
		for(int col=0; col<4; ++col)
			for(int row=0; row<4; ++row) result.m[col*4 + row] = aA.m[row*4 + col];
		return result;
	}

	cMatrixNVRHI InvertNVRHI(const cMatrixNVRHI &aA)
	{
		double a[4][8];
		for(int row=0; row<4; ++row)
			for(int col=0; col<4; ++col)
			{
				a[row][col] = aA.m[col*4 + row];
				a[row][col+4] = row == col ? 1.0 : 0.0;
			}

		for(int pivot=0; pivot<4; ++pivot)
		{
			int best = pivot;
			for(int row=pivot+1; row<4; ++row)
				if(std::fabs(a[row][pivot]) > std::fabs(a[best][pivot])) best = row;
			if(std::fabs(a[best][pivot]) < 1.0e-12) return aA;
			if(best != pivot) for(int col=0; col<8; ++col) std::swap(a[pivot][col], a[best][col]);

			const double divisor = a[pivot][pivot];
			for(int col=0; col<8; ++col) a[pivot][col] /= divisor;
			for(int row=0; row<4; ++row)
			{
				if(row == pivot) continue;
				const double factor = a[row][pivot];
				for(int col=0; col<8; ++col) a[row][col] -= factor * a[pivot][col];
			}
		}

		cMatrixNVRHI result;
		for(int row=0; row<4; ++row)
			for(int col=0; col<4; ++col) result.m[col*4 + row] = (float)a[row][col+4];
		return result;
	}

	//-----------------------------------------------------------------------

	iLowLevelGraphics* CreateGraphicsNVRHI()
	{
		if(!cVulkanContext::IsSupported()) return NULL;
		return hplNew( cLowLevelGraphicsNVRHI, () );
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// CONSTRUCTORS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cLowLevelGraphicsNVRHI::cLowLevelGraphicsNVRHI() : mpWindow(NULL, SDL_DestroyWindow), mContext(false)
	{
		mbFullscreen = false;
		mbGrab = false;
		mbVsync = false;
		mfGammaCorrection = 1.0f;

		mlCommandListId = 1;
		mlFrame = 1;
		mlPendingUpload = 0;
		mlDrawsInCommandList = 0;
		mbQueryActive = false;

		mpFrameBuffer = NULL;
		mlTargetLayout = 0;
		mlAlphaTargets = 0;
		mlDrawTargets = 0xFF;
		mPresentFormat = nvrhi::Format::UNKNOWN;

		// The same start values as in the OpenGL backend
		memset(&mState, 0, sizeof(mState));
		mState.mlSrcColor = mState.mlSrcAlpha = eBlendFunc_One;
		mState.mlDestColor = mState.mlDestAlpha = eBlendFunc_Zero;
		mState.mlColorMask = 0xF;
		mState.mbDepthTest = true;
		mState.mbDepthWrite = true;
		mState.mlDepthFunc = eDepthTestFunc_LessOrEqual;
		mState.mbCull = true;
		mState.mlStencilReadMask = mState.mlStencilWriteMask = 0xFF;
		for(cStencilFace &face : mState.mvStencil)
			face = { eStencilFunc_Always, eStencilOp_Keep, eStencilOp_Keep, eStencilOp_Keep };
		mlStencilRef = 0;
		mbPolygonOffset = false;
		mbScissor = false;

		mClearColor = cColor(0,0);
		mfClearDepth = 1.0f;
		mlClearStencil = 0;

		memset(&mVertexState, 0, sizeof(mVertexState));
		memset(&mWrittenVertexState, 0, sizeof(mWrittenVertexState));
		memset(&mFragmentState, 0, sizeof(mFragmentState));
		memset(&mWrittenFragmentState, 0, sizeof(mWrittenFragmentState));
		for(float &fX : mVertexState.mvCurrentColor) fX = 1.0f;
		mVertexState.mvCurrentNormal[2] = 1.0f;
		for(int i=0; i<klFixedUnitsNVRHI; ++i) mVertexState.mvCurrentTexCoord[i][3] = 1.0f;
		mFragmentState.mlAlphaFunc = eAlphaTestFunc_GreaterOrEqual;
		mFragmentState.mfAlphaRef = 0.6f;
		mbConstantsLost = true;
		mpWrittenProgram = NULL;

		mvModelView.push_back(gIdentityNVRHI);
		mvProjection.push_back(gIdentityNVRHI);
		for(cTextureUnit &unit : mvUnits) unit.mvMatrixStack.push_back(gIdentityNVRHI);
		mlActiveUnit = 0;
		mpProgram = NULL;

		mpBoundBuffer = NULL;
		mbBoundArraysOutdated = false;
	}

	//-----------------------------------------------------------------------

	cLowLevelGraphicsNVRHI::~cLowLevelGraphicsNVRHI()
	{
		if(!mpCommandList) return;
		// The command list and its last commands keep each other alive until they are collected.
		mpCommandList->close();
		GetDevice()->executeCommandList(mpCommandList);
		mContext.WaitIdle();
		GetDevice()->runGarbageCollection();
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// GENERAL SETUP
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	bool cLowLevelGraphicsNVRHI::Init(int alWidth, int alHeight, int alDisplay, int alBpp, int abFullscreen,
		int alMultisampling, eGpuProgramFormat aGpuProgramFormat,const tString& asWindowCaption,
		const cVector2l &avWindowPos)
	{
		mvScreenSize = cVector2l(alWidth, alHeight);
		mbFullscreen = abFullscreen != 0;

		unsigned int lFlags = SDL_WINDOW_VULKAN;
		if(alWidth == 0 && alHeight == 0)
		{
			mvScreenSize = cVector2l(800,600);
			lFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
		}
		else if(mbFullscreen)
		{
			lFlags |= SDL_WINDOW_FULLSCREEN;
		}

		Log(" Setting video mode: %d x %d - %d bpp\n", alWidth, alHeight, alBpp);
		mpWindow.reset(SDL_CreateWindow(asWindowCaption.c_str(),
							SDL_WINDOWPOS_CENTERED_DISPLAY(alDisplay), SDL_WINDOWPOS_CENTERED_DISPLAY(alDisplay),
							mvScreenSize.x, mvScreenSize.y, lFlags));
		if(!mpWindow)
		{
			FatalError("Unable to initialize display! %s\n", SDL_GetError());
			return false;
		}
		SDL_GetWindowSize(mpWindow.get(), &mvScreenSize.x, &mvScreenSize.y);
		if(mbGrab) SetWindowGrab(true);

		Log(" Setting up Vulkan\n");
		if(!mContext.Init(mpWindow.get(), mbVsync))
		{
			FatalError("Unable to set up Vulkan. Set RenderBackend to OpenGL in the Graphics section of the settings to use OpenGL.\n");
			return false;
		}
		mpGeometryHeap.reset(new cGeometryHeapNVRHI(&mContext));

		nvrhi::CommandListParameters params;
		// The smallest amount of upload memory that is allocated at once
		params.uploadChunkSize = 4 * 1024 * 1024;
		mpCommandList = GetDevice()->createCommandList(params);
		OpenCommandList();

		if(!CreateSharedResources() || !CreateRenderTargets())
		{
			FatalError("Unable to create the resources for the Vulkan backend\n");
			return false;
		}

		ShowCursor(false);
		SetCurrentFrameBuffer(NULL);
		ClearFrameBuffer(eClearFrameBufferFlag_Color | eClearFrameBufferFlag_Depth | eClearFrameBufferFlag_Stencil);
		SwapBuffers();
		return true;
	}

	//-----------------------------------------------------------------------

	int cLowLevelGraphicsNVRHI::GetCaps(eGraphicCaps aType)
	{
		switch(aType)
		{
		case eGraphicCaps_TextureTargetRectangle:
		case eGraphicCaps_VertexBufferObject:
		case eGraphicCaps_TwoSideStencil:
		case eGraphicCaps_AnisotropicFiltering:
		case eGraphicCaps_TextureCompression:
		case eGraphicCaps_TextureCompression_DXTC:
		case eGraphicCaps_AutoGenerateMipMaps:
		case eGraphicCaps_RenderToTexture:
		case eGraphicCaps_PackedDepthStencil:
		case eGraphicCaps_TextureFloat:
		case eGraphicCaps_PolygonOffset:
		case eGraphicCaps_ShaderModel_2:			return 1;
		case eGraphicCaps_ShaderModel_3:
		case eGraphicCaps_ShaderModel_4:			return mbForceShaderModel3And4Off ? 0 : 1;
		case eGraphicCaps_MaxTextureImageUnits:		return kMaxTextureUnits;
		case eGraphicCaps_MaxTextureCoordUnits:		return klFixedUnitsNVRHI;
		case eGraphicCaps_MaxUserClipPlanes:		return kMaxClipPlanes;
		case eGraphicCaps_MaxAnisotropicFiltering:	return (int)mContext.GetMaxAnisotropy();
		case eGraphicCaps_MaxDrawBuffers:
		case eGraphicCaps_MaxColorRenderTargets:	return kMaxDrawColorBuffers;
		default:									return 0;
		}
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::ShowCursor(bool abX)
	{
		SDL_ShowCursor(abX ? SDL_ENABLE : SDL_DISABLE);
	}

	void cLowLevelGraphicsNVRHI::SetWindowGrab(bool abX)
	{
		mbGrab = abX;
		if(mpWindow) SDL_SetWindowGrab(mpWindow.get(), abX ? SDL_TRUE : SDL_FALSE);
	}

	void cLowLevelGraphicsNVRHI::SetRelativeMouse(bool abX)
	{
		SDL_SetRelativeMouseMode(abX ? SDL_TRUE : SDL_FALSE);
	}

	void cLowLevelGraphicsNVRHI::SetWindowCaption(const tString &asName)
	{
		// The same title as in the OpenGL backend
		SDL_SetWindowTitle(mpWindow.get(), "Amnesia - The Dark Descent (NakedAmnesiaTDD Edition)");
	}

	bool cLowLevelGraphicsNVRHI::GetWindowMouseFocus()
	{
		return (SDL_GetWindowFlags(mpWindow.get()) & SDL_WINDOW_MOUSE_FOCUS) != 0;
	}

	bool cLowLevelGraphicsNVRHI::GetWindowInputFocus()
	{
		return (SDL_GetWindowFlags(mpWindow.get()) & SDL_WINDOW_INPUT_FOCUS) != 0;
	}

	bool cLowLevelGraphicsNVRHI::GetWindowIsVisible()
	{
		return (SDL_GetWindowFlags(mpWindow.get()) & SDL_WINDOW_SHOWN) != 0;
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetVsyncActive(bool abX, bool abAdaptive)
	{
		mbVsync = abX;
		mContext.SetVsync(abX);
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// DATA CREATION
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	iFontData* cLowLevelGraphicsNVRHI::CreateFontData(const tString &asName)
	{
		return hplNew( cSDLFontData, (asName, this) );
	}

	iTexture* cLowLevelGraphicsNVRHI::CreateTexture(const tString &asName, eTextureType aType, eTextureUsage aUsage)
	{
		return hplNew( cTextureNVRHI, (asName, aType, aUsage, this) );
	}

	iVertexBuffer* cLowLevelGraphicsNVRHI::CreateVertexBuffer(	eVertexBufferType aType, eVertexBufferDrawType aDrawType,
																eVertexBufferUsageType aUsageType,
																int alReserveVtxSize,int alReserveIdxSize)
	{
		return hplNew( cVertexBufferNVRHI, (this, aType, aDrawType, aUsageType, alReserveVtxSize, alReserveIdxSize) );
	}

	iGpuProgram* cLowLevelGraphicsNVRHI::CreateGpuProgram(const tString& asName)
	{
		return hplNew( cGpuProgramNVRHI, (asName, this) );
	}

	iGpuShader* cLowLevelGraphicsNVRHI::CreateGpuShader(const tString& asName, eGpuShaderType aType)
	{
		return hplNew( cGpuShaderNVRHI, (asName, aType, this) );
	}

	iFrameBuffer* cLowLevelGraphicsNVRHI::CreateFrameBuffer(const tString& asName)
	{
		return hplNew( cFrameBufferNVRHI, (asName, this) );
	}

	iDepthStencilBuffer* cLowLevelGraphicsNVRHI::CreateDepthStencilBuffer(const cVector2l& avSize, int alDepthBits, int alStencilBits)
	{
		return hplNew( cDepthStencilBufferNVRHI, (avSize, alDepthBits, alStencilBits, this) );
	}

	iOcclusionQuery* cLowLevelGraphicsNVRHI::CreateOcclusionQuery()
	{
		return hplNew( cOcclusionQueryNVRHI, (this) );
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// RENDER STATE
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetColorWriteActive(bool abR,bool abG,bool abB,bool abA)
	{
		mState.mlColorMask = (abR ? 1 : 0) | (abG ? 2 : 0) | (abB ? 4 : 0) | (abA ? 8 : 0);
	}

	void cLowLevelGraphicsNVRHI::SetAlphaTestFunc(eAlphaTestFunc aFunc,float afRef)
	{
		mFragmentState.mlAlphaFunc = aFunc;
		mFragmentState.mfAlphaRef = std::min(std::max(afRef, 0.0f), 1.0f);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetStencil(eStencilFunc aFunc,int alRef, unsigned int aMask,
		eStencilOp aFailOp,eStencilOp aZFailOp,eStencilOp aZPassOp)
	{
		SetStencilTwoSide(aFunc, aFunc, alRef, aMask, aFailOp, aZFailOp, aZPassOp, aFailOp, aZFailOp, aZPassOp);
	}

	void cLowLevelGraphicsNVRHI::SetStencilTwoSide(eStencilFunc aFrontFunc,eStencilFunc aBackFunc,
		int alRef, unsigned int aMask,
		eStencilOp aFrontFailOp,eStencilOp aFrontZFailOp,eStencilOp aFrontZPassOp,
		eStencilOp aBackFailOp,eStencilOp aBackZFailOp,eStencilOp aBackZPassOp)
	{
		mlStencilRef = std::min(std::max(alRef, 0), 255);
		mState.mlStencilReadMask = (unsigned char)(aMask & 0xFF);
		mState.mvStencil[0] = { (unsigned char)aFrontFunc, (unsigned char)aFrontFailOp,
								(unsigned char)aFrontZFailOp, (unsigned char)aFrontZPassOp };
		mState.mvStencil[1] = { (unsigned char)aBackFunc, (unsigned char)aBackFailOp,
								(unsigned char)aBackZFailOp, (unsigned char)aBackZPassOp };
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetScissorRect(const cVector2l& avPos, const cVector2l& avSize)
	{
		// Row 0 is the bottom row. The rect is cut to the size of the target when it is used.
		const int lY = (mvFrameBufferTotalSize.y - avPos.y) - avSize.y;
		mScissorRect = nvrhi::Rect(avPos.x, avPos.x + std::max(avSize.x, 0), lY, lY + std::max(avSize.y, 0));
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetClipPlane(int alIdx, const cPlanef& aPlane)
	{
		mvClipPlanes[alIdx] = aPlane;

		// Planes are transformed to eye space when they are set.
		const cMatrixNVRHI inverse = InvertNVRHI(mvModelView.back());
		const float vPlane[4] = { aPlane.a, aPlane.b, aPlane.c, aPlane.d };
		for(int col=0; col<4; ++col)
		{
			float v = 0;
			for(int row=0; row<4; ++row) v += vPlane[row] * inverse.m[col*4 + row];
			mVertexState.mvClipPlane[alIdx][col] = v;
		}
	}

	void cLowLevelGraphicsNVRHI::SetClipPlaneActive(int alIdx, bool abX)
	{
		if(abX)	mVertexState.mlClipPlaneMask |= 1 << alIdx;
		else	mVertexState.mlClipPlaneMask &= ~(1 << alIdx);
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetColor(const cColor &aColor)
	{
		float *pDest = mVertexState.mvCurrentColor;
		pDest[0] = aColor.r; pDest[1] = aColor.g; pDest[2] = aColor.b; pDest[3] = aColor.a;
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetBlendFunc(eBlendFunc aSrcFactor, eBlendFunc aDestFactor)
	{
		SetBlendFuncSeparate(aSrcFactor, aDestFactor, aSrcFactor, aDestFactor);
	}

	void cLowLevelGraphicsNVRHI::SetBlendFuncSeparate(	eBlendFunc aSrcFactorColor, eBlendFunc aDestFactorColor,
														eBlendFunc aSrcFactorAlpha, eBlendFunc aDestFactorAlpha)
	{
		mState.mlSrcColor = (unsigned char)aSrcFactorColor;
		mState.mlDestColor = (unsigned char)aDestFactorColor;
		mState.mlSrcAlpha = (unsigned char)aSrcFactorAlpha;
		mState.mlDestAlpha = (unsigned char)aDestFactorAlpha;
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetPolygonOffset(float afBias,float afSlopeScaleBias)
	{
		mState.mlDepthBias = (int)std::lround(afBias);
		mState.mfSlopeBias = afSlopeScaleBias;
		// NVRHI turns everything off if the constant part is 0.
		if(mState.mlDepthBias == 0 && afSlopeScaleBias != 0) mState.mlDepthBias = afSlopeScaleBias > 0 ? 1 : -1;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// MATRIX
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	std::vector<cMatrixNVRHI>& cLowLevelGraphicsNVRHI::GetMatrixStack(eMatrix aType)
	{
		switch(aType)
		{
		case eMatrix_Projection:	return mvProjection;
		case eMatrix_Texture:		return mvUnits[std::min(mlActiveUnit, (unsigned int)kMaxTextureUnits-1)].mvMatrixStack;
		default:					return mvModelView;
		}
	}

	void cLowLevelGraphicsNVRHI::PushMatrix(eMatrix aMtxType)
	{
		std::vector<cMatrixNVRHI> &vStack = GetMatrixStack(aMtxType);
		const cMatrixNVRHI top = vStack.back();
		vStack.push_back(top);
	}

	void cLowLevelGraphicsNVRHI::PopMatrix(eMatrix aMtxType)
	{
		std::vector<cMatrixNVRHI> &vStack = GetMatrixStack(aMtxType);
		if(vStack.size() > 1) vStack.pop_back();
	}

	void cLowLevelGraphicsNVRHI::SetIdentityMatrix(eMatrix aMtxType)
	{
		GetMatrixStack(aMtxType).back() = gIdentityNVRHI;
	}

	void cLowLevelGraphicsNVRHI::SetMatrix(eMatrix aMtxType, const cMatrixf& a_mtxA)
	{
		cMatrixNVRHI &dest = GetMatrixStack(aMtxType).back();
		for(int row=0; row<4; ++row)
			for(int col=0; col<4; ++col) dest.m[col*4 + row] = a_mtxA.m[row][col];
	}

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetOrthoProjection(const cVector2f& avSize, float afMin, float afMax)
	{
		SetOrthoProjection(cVector3f(0, 0, afMin), cVector3f(avSize.x, avSize.y, afMax));
	}

	void cLowLevelGraphicsNVRHI::SetOrthoProjection(const cVector3f& avMin, const cVector3f& avMax)
	{
		// glOrtho(min.x, max.x, max.y, min.y, min.z, max.z)
		cMatrixNVRHI mtx = gIdentityNVRHI;
		mtx.m[0] = 2.0f / (avMax.x - avMin.x);
		mtx.m[5] = 2.0f / (avMin.y - avMax.y);
		mtx.m[10] = -2.0f / (avMax.z - avMin.z);
		mtx.m[12] = -(avMax.x + avMin.x) / (avMax.x - avMin.x);
		mtx.m[13] = -(avMin.y + avMax.y) / (avMin.y - avMax.y);
		mtx.m[14] = -(avMax.z + avMin.z) / (avMax.z - avMin.z);
		mvProjection.back() = mtx;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// TEXTURE OPERATIONS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cLowLevelGraphicsNVRHI::SetTexture(unsigned int alUnit,iTexture* apTex)
	{
		if(alUnit >= kMaxTextureUnits) return;
		mlActiveUnit = alUnit;

		cTextureNVRHI *pTexture = static_cast<cTextureNVRHI*>(apTex);
		mvUnits[alUnit].mpEnabled = pTexture;
		if(pTexture) mvUnits[alUnit].mvBound[pTexture->GetType()] = pTexture;
	}

	//-----------------------------------------------------------------------

}
