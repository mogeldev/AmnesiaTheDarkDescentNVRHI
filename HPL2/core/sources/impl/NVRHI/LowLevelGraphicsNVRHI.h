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

#ifndef HPL_LOWLEVELGRAPHICS_NVRHI_H
#define HPL_LOWLEVELGRAPHICS_NVRHI_H

#include "GeometryHeapNVRHI.h"
#include "GpuProgramNVRHI.h"
#include "VertexBufferNVRHI.h"
#include "VulkanContext.h"

#include "graphics/LowLevelGraphics.h"

#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace hpl {

	class cFrameBufferNVRHI;
	class cTextureNVRHI;

	//---------------------------------------------------

	/** Every draw call can need a new version of each constant buffer. */
	const int klMaxDrawsPerCommandListNVRHI = 4096;

	/** Texture units that work without a program */
	const int klFixedUnitsNVRHI = 3;

	/** Column major as in OpenGL and in the shaders */
	struct cMatrixNVRHI
	{
		float m[16];
	};

	extern const cMatrixNVRHI gIdentityNVRHI;
	cMatrixNVRHI MultiplyNVRHI(const cMatrixNVRHI &aA, const cMatrixNVRHI &aB);
	cMatrixNVRHI TransposeNVRHI(const cMatrixNVRHI &aA);
	/** A matrix that can not be inverted is not changed. */
	cMatrixNVRHI InvertNVRHI(const cMatrixNVRHI &aA);

	// The uniform blocks in ShaderTranslatorNVRHI.cpp
	struct cVertexStateNVRHI
	{
		cMatrixNVRHI mModelViewProj;
		cMatrixNVRHI mModelView;
		cMatrixNVRHI mNormalMatrix;
		cMatrixNVRHI mvTextureMatrix[klFixedUnitsNVRHI];
		float mvClipPlane[kMaxClipPlanes][4];
		float mvCurrentColor[4];
		float mvCurrentNormal[4];
		float mvCurrentTexCoord[klFixedUnitsNVRHI][4];
		int mlAttributeMask;
		int mlClipPlaneMask;
		int mvPadding[2];
	};

	struct cFragmentStateNVRHI
	{
		int mlAlphaFunc;
		int mvPadding0[3];
		float mfAlphaRef;
		float mvPadding1[3];
	};

	//---------------------------------------------------

	/**
	 * Vulkan render backend on top of NVRHI. The interface still has the state
	 * model of OpenGL, so this keeps all states and looks up the pipeline that
	 * fits for every draw call.
	 */
	class cLowLevelGraphicsNVRHI : public iLowLevelGraphics
	{
	public:
		cLowLevelGraphicsNVRHI();
		~cLowLevelGraphicsNVRHI();

		/////////////// GENERAL SETUP ///////////////////////

		bool Init(	int alWidth, int alHeight, int alDisplay, int alBpp, int abFullscreen, int alMultisampling,
					eGpuProgramFormat aGpuProgramFormat,const tString& asWindowCaption,
					const cVector2l &avWindowPos);

		eGpuProgramFormat GetGpuProgramFormat(){ return eGpuProgramFormat_GLSL; }
		int GetCaps(eGraphicCaps aType);

		void ShowCursor(bool abX);
		void SetWindowGrab(bool abX);
		void SetRelativeMouse(bool abX);
		void SetWindowCaption(const tString &asName);
		bool GetWindowMouseFocus();
		bool GetWindowInputFocus();
		bool GetWindowIsVisible();
		bool GetFullscreenModeActive(){ return mbFullscreen; }

		void SetVsyncActive(bool abX, bool abAdaptive=false);
		void SetMultisamplingActive(bool abX){}
		int GetMultisampling(){ return 0; }

		void SetGammaCorrection(float afX){ mfGammaCorrection = afX; }
		float GetGammaCorrection(){ return mfGammaCorrection; }

		cVector2f GetScreenSizeFloat(){ return cVector2f((float)mvScreenSize.x, (float)mvScreenSize.y); }
		const cVector2l& GetScreenSizeInt(){ return mvScreenSize; }

		/////////////// DATA CREATION //////////////////////

		iFontData* CreateFontData(const tString &asName);
		iTexture* CreateTexture(const tString &asName, eTextureType aType, eTextureUsage aUsage);
		iVertexBuffer* CreateVertexBuffer(	eVertexBufferType aType, eVertexBufferDrawType aDrawType,
											eVertexBufferUsageType aUsageType,
											int alReserveVtxSize=0,int alReserveIdxSize=0);
		iGpuProgram* CreateGpuProgram(const tString& asName);
		iGpuShader* CreateGpuShader(const tString& asName, eGpuShaderType aType);
		iFrameBuffer* CreateFrameBuffer(const tString& asName);
		iDepthStencilBuffer* CreateDepthStencilBuffer(const cVector2l& avSize, int alDepthBits, int alStencilBits);
		iOcclusionQuery* CreateOcclusionQuery();

		/////////// FRAME BUFFER OPERATIONS ///////

		void ClearFrameBuffer(tClearFrameBufferFlag aFlags);
		void SetClearColor(const cColor& aCol){ mClearColor = aCol; }
		void SetClearDepth(float afDepth){ mfClearDepth = afDepth; }
		void SetClearStencil(int alVal){ mlClearStencil = alVal; }

		void CopyFrameBufferToTexure(	iTexture* apTex, const cVector2l &avPos,
										const cVector2l &avSize, const cVector2l &avTexOffset=0);
		cBitmap* CopyFrameBufferToBitmap(const cVector2l &avScreenPos=0, const cVector2l &avScreenSize=-1);

		void WaitAndFinishRendering();
		void FlushRendering(){ Submit(); }
		void SwapBuffers();

		void SetCurrentFrameBuffer(iFrameBuffer* apFrameBuffer, const cVector2l &avPos = 0, const cVector2l& avSize = -1);
		iFrameBuffer* GetCurrentFrameBuffer();
		void SetFrameBufferDrawTargets(int *apTargets, int alNumOfTargets);

		/////////// RENDER STATE ////////////////////////////

		void SetColorWriteActive(bool abR,bool abG,bool abB,bool abA);
		void SetDepthWriteActive(bool abX){ mState.mbDepthWrite = abX; }

		void SetCullActive(bool abX){ mState.mbCull = abX; }
		void SetCullMode(eCullMode aMode){ mState.mbFrontIsCCW = aMode == eCullMode_Clockwise; }

		void SetDepthTestActive(bool abX){ mState.mbDepthTest = abX; }
		void SetDepthTestFunc(eDepthTestFunc aFunc){ mState.mlDepthFunc = (unsigned char)aFunc; }

		void SetAlphaTestActive(bool abX){ mState.mbAlphaTest = abX; }
		void SetAlphaTestFunc(eAlphaTestFunc aFunc,float afRef);

		void SetStencilActive(bool abX){ mState.mbStencil = abX; }
		void SetStencilWriteMask(unsigned int alMask){ mState.mlStencilWriteMask = (unsigned char)alMask; }
		void SetStencil(eStencilFunc aFunc,int alRef, unsigned int aMask,
						eStencilOp aFailOp,eStencilOp aZFailOp,eStencilOp aZPassOp);
		void SetStencilTwoSide(	eStencilFunc aFrontFunc,eStencilFunc aBackFunc,
								int alRef, unsigned int aMask,
								eStencilOp aFrontFailOp,eStencilOp aFrontZFailOp,eStencilOp aFrontZPassOp,
								eStencilOp aBackFailOp,eStencilOp aBackZFailOp,eStencilOp aBackZPassOp);

		void SetScissorActive(bool abX){ mbScissor = abX; }
		void SetScissorRect(const cVector2l& avPos, const cVector2l& avSize);

		void SetClipPlane(int alIdx, const cPlanef& aPlane);
		cPlanef GetClipPlane(int alIdx){ return mvClipPlanes[alIdx]; }
		void SetClipPlaneActive(int alIdx, bool abX);

		void SetColor(const cColor &aColor);

		void SetBlendActive(bool abX){ mState.mbBlend = abX; }
		void SetBlendFunc(eBlendFunc aSrcFactor, eBlendFunc aDestFactor);
		void SetBlendFuncSeparate(	eBlendFunc aSrcFactorColor, eBlendFunc aDestFactorColor,
									eBlendFunc aSrcFactorAlpha, eBlendFunc aDestFactorAlpha);

		void SetPolygonOffsetActive(bool abX){ mbPolygonOffset = abX; }
		void SetPolygonOffset(float afBias,float afSlopeScaleBias);

		/////////// MATRIX //////////////////////////////////

		void PushMatrix(eMatrix aMtxType);
		void PopMatrix(eMatrix aMtxType);
		void SetIdentityMatrix(eMatrix aMtxType);
		void SetMatrix(eMatrix aMtxType, const cMatrixf& a_mtxA);
		void SetOrthoProjection(const cVector2f& avSize, float afMin, float afMax);
		void SetOrthoProjection(const cVector3f& avMin, const cVector3f& avMax);

		/////////// TEXTURE OPERATIONS ///////////////////////

		void SetTexture(unsigned int alUnit,iTexture* apTex);
		void SetActiveTextureUnit(unsigned int alUnit){ mlActiveUnit = alUnit; }
		// Nothing in the game or the tools changes the texture environment.
		void SetTextureEnv(eTextureParam aParam, int alVal){}
		void SetTextureConstantColor(const cColor &aColor){}

		/////////// DRAWING ///////////////////////////////

		void DrawTriangle(tVertexVec& avVtx);

		void DrawQuad(	const cVector3f &avPos,const cVector2f &avSize, const cColor& aColor=cColor(1,1));
		void DrawQuad(	const cVector3f &avPos,const cVector2f &avSize,
						const cVector2f &avMinTexCoord,const cVector2f &avMaxTexCoord,
						const cColor& aColor=cColor(1,1));
		void DrawQuad(	const cVector3f &avPos,const cVector2f &avSize,
						const cVector2f &avMinTexCoord0,const cVector2f &avMaxTexCoord0,
						const cVector2f &avMinTexCoord1,const cVector2f &avMaxTexCoord1,
						const cColor& aColor=cColor(1,1));
		void DrawQuad(const tVertexVec &avVtx);
		void DrawQuad(const tVertexVec &avVtx, const cColor aCol);
		void DrawQuad(const tVertexVec &avVtx,const float afZ);
		void DrawQuad(const tVertexVec &avVtx,const float afZ,const cColor &aCol);
		void DrawQuadMultiTex(const tVertexVec &avVtx,const tVector3fVec &avExtraUvs);

		void DrawLine(const cVector3f& avBegin, const cVector3f& avEnd, cColor aCol);
		void DrawLine(const cVector3f& avBegin, const cColor& aBeginCol, const cVector3f& avEnd, const cColor& aEndCol);
		void DrawBoxMinMax(const cVector3f& avMin, const cVector3f& avMax, cColor aCol);
		void DrawSphere(const cVector3f& avPos, float afRadius, cColor aCol);
		void DrawSphere(const cVector3f& avPos, float afRadius, cColor aColX, cColor aColY, cColor aColZ);
		void DrawLineQuad(const cRect2f& aRect, float afZ, cColor aCol);
		void DrawLineQuad(const cVector3f &avPos,const cVector2f &avSize, cColor aCol);

		/////////// VERTEX BATCHING /////////////////////////

		void AddVertexToBatch(const cVertex *apVtx);
		void AddVertexToBatch(const cVertex *apVtx, const cVector3f* avTransform);
		void AddVertexToBatch(const cVertex *apVtx, const cMatrixf* aMtx){}
		void AddVertexToBatch_Size2D(const cVertex *apVtx, const cVector3f* avTransform,
										const cColor* apCol,const float& mfW, const float& mfH);
		void AddVertexToBatch_Raw(	const cVector3f& avPos, const cColor &aColor,
									const cVector3f& avTex);
		void AddIndexToBatch(int alIndex){ mvBatchIndices.push_back(alIndex); }
		// Nothing uses the extra coordinates.
		void AddTexCoordToBatch(unsigned int alUnit,const cVector3f *apCoord){}
		void SetBatchTextureUnitActive(unsigned int alUnit,bool abActive){}
		void FlushTriBatch(tVtxBatchFlag aTypeFlags, bool abAutoClear=true);
		void FlushQuadBatch(tVtxBatchFlag aTypeFlags, bool abAutoClear=true);
		void ClearBatch();

		///// NVRHI Specific ////////////////////////////

		nvrhi::IDevice* GetDevice(){ return mContext.GetDevice(); }
		nvrhi::ICommandList* GetCommandList(){ return mpCommandList; }
		cGeometryHeapNVRHI* GetGeometryHeap(){ return mpGeometryHeap.get(); }
		cVulkanContext* GetContext(){ return &mContext; }

		/** Never 0 */
		unsigned int GetFrame() const { return mlFrame; }
		/** Has to be called after data was added to the command list, so that not too much piles up. */
		void OnUpload(size_t alSize);

		nvrhi::ISampler* GetCachedSampler(const nvrhi::SamplerDesc &aDesc);
		void OnTextureDestroyed(cTextureNVRHI *apTexture);
		void OnFrameBufferDestroyed(cFrameBufferNVRHI *apFrameBuffer);
		void OnProgramDestroyed(cGpuProgramNVRHI *apProgram);
		void BindProgram(cGpuProgramNVRHI *apProgram){ mpProgram = apProgram; }

		void BindVertexArrays(cVertexBufferNVRHI *apBuffer, const cVertexArraysNVRHI &aArrays);
		/** The buffer stays bound but its data on the GPU is somewhere else now. */
		void OnVertexBufferChanged(cVertexBufferNVRHI *apBuffer);
		void OnVertexBufferDestroyed(cVertexBufferNVRHI *apBuffer);
		void DrawBoundArrays(eVertexBufferDrawType aType, const unsigned int *apIndices, int alCount);
		void DrawBoundArrays(nvrhi::PrimitiveType aType, const cGeometrySlice &aIndices, int alCount);

		void BeginQuery(VkQueryPool aPool, uint32_t alIndex);
		void EndQuery(VkQueryPool aPool, uint32_t alIndex);
		/** Changes with every submit */
		uint64_t GetCommandListId() const { return mlCommandListId; }

		/** Sends all recorded commands to the GPU. \return The id of the submission. */
		uint64_t Submit();

	private:
		enum eConstantBuffer
		{
			eConstantBuffer_VertexUniforms,
			eConstantBuffer_FragmentUniforms,
			eConstantBuffer_VertexState,
			eConstantBuffer_FragmentState,
			eConstantBuffer_LastEnum
		};

		struct cStencilFace
		{
			unsigned char mlFunc, mlFail, mlDepthFail, mlPass;
		};

		/** All states that need their own pipeline. Is compared as raw memory. */
		struct cPipelineState
		{
			nvrhi::IShader *mpVertexShader;
			nvrhi::IShader *mpFragmentShader;
			unsigned int mlVertexLayout;
			unsigned int mlTargetLayout;
			int mlDepthBias;
			float mfSlopeBias;
			cStencilFace mvStencil[2];
			unsigned char mlStencilReadMask, mlStencilWriteMask;
			unsigned char mlSrcColor, mlDestColor, mlSrcAlpha, mlDestAlpha;
			unsigned char mlColorMask;
			/** Bit per target, the others always keep an alpha of 1 */
			unsigned char mlAlphaTargets;
			/** Bit per target that is drawn to */
			unsigned char mlDrawTargets;
			unsigned char mlDepthFunc;
			unsigned char mlPrimitive;
			bool mbBlend, mbDepthTest, mbDepthWrite, mbAlphaTest, mbCull, mbFrontIsCCW, mbStencil;
			unsigned char mvPadding[6];
		};

		struct cBindingKey
		{
			nvrhi::ITexture *mvTextures[klMaxShaderSamplers];
			nvrhi::ISampler *mvSamplers[klMaxShaderSamplers];
		};

		template<class T> struct cMemoryHash
		{
			size_t operator()(const T &aX) const
			{
				static_assert(sizeof(T) % 8 == 0, "Is read in blocks of 8 bytes");
				uint64_t lHash = 14695981039346656037ull;
				for(size_t i=0; i<sizeof(T); i+=8)
				{
					uint64_t lBlock;
					memcpy(&lBlock, reinterpret_cast<const unsigned char*>(&aX) + i, 8);
					lHash = (lHash ^ lBlock) * 1099511628211ull;
					lHash ^= lHash >> 32;
				}
				return (size_t)lHash;
			}
		};
		template<class T> struct cMemoryEqual
		{
			bool operator()(const T &aA, const T &aB) const { return memcmp(&aA, &aB, sizeof(T)) == 0; }
		};

		struct cCachedBindingSet
		{
			nvrhi::BindingSetHandle mpSet;
			unsigned int mlLastFrame = 0;
		};

		struct cTextureUnit
		{
			// Programs read the texture that was bound last for their type, even if the unit is off.
			cTextureNVRHI *mvBound[eTextureType_LastEnum] = {};
			/** Only for drawing without a program */
			cTextureNVRHI *mpEnabled = NULL;
			std::vector<cMatrixNVRHI> mvMatrixStack;
		};

		bool CreateSharedResources();
		bool CreateRenderTargets();
		bool CreatePresentPipeline(nvrhi::IFramebuffer *apFramebuffer);
		void OpenCommandList();

		std::vector<cMatrixNVRHI>& GetMatrixStack(eMatrix aType);
		void WriteConstants(eConstantBuffer aBuffer, const void *apData);

		/** Draws a rectangle over the whole target, for clears that only change a part of the bits. */
		void DrawClear(bool abColor, bool abStencil);

		/** The shaders for drawing without a program, there is one for each combination of texture types. */
		const cShaderStageNVRHI* GetFixedFragmentStage(cTextureNVRHI **apTextures);

		unsigned int GetInputLayout(const cVertexArraysNVRHI &aArrays);
		unsigned int GetTargetLayout(const nvrhi::FramebufferInfoEx &aInfo);
		nvrhi::IGraphicsPipeline* GetPipeline(const cPipelineState &aState, const nvrhi::FramebufferInfoEx &aInfo);
		nvrhi::IBindingSet* GetBindingSet(const cBindingKey &aKey);

		/** Sets up everything for a draw call with the current state. */
		bool PrepareDraw(nvrhi::PrimitiveType aType, const cVertexArraysNVRHI &aArrays, const cGeometrySlice *apIndices);

		/** Draws vertices in the layout of the batch, see klBatchStride. The indices are optional. */
		void DrawVertices(nvrhi::PrimitiveType aType, const float *apVertices, int alCount, tVtxBatchFlag aFlags,
							const unsigned int *apIndices=NULL, int alIndexCount=0);
		void DrawVertices(nvrhi::PrimitiveType aType, const cVertex *apVertices, int alCount);
		void DrawLines(nvrhi::PrimitiveType aType, const std::vector<cVector3f> &avPoints, const cColor &aCol);
		void DrawCircle(int alAxis, const cVector3f& avPos, float afRadius, const cColor &aCol);
		void FlushBatch(eVertexBufferDrawType aType, tVtxBatchFlag aFlags, bool abAutoClear);
		void AddBatchVertex(const cVector3f &avPos, const cColor &aCol, const cVector3f &avTex, const cVector3f &avNormal);

		// Window
		// Has to be destroyed after the context, so it is in front of it.
		std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> mpWindow;
		cVector2l mvScreenSize;
		bool mbFullscreen;
		bool mbGrab;
		bool mbVsync;
		float mfGammaCorrection;

		cVulkanContext mContext;
		nvrhi::CommandListHandle mpCommandList;
		uint64_t mlCommandListId;
		std::deque<uint64_t> mvSubmissions;
		std::unique_ptr<cGeometryHeapNVRHI> mpGeometryHeap;

		unsigned int mlFrame;
		size_t mlPendingUpload;
		int mlDrawsInCommandList;
		bool mbQueryActive;

		// The screen
		nvrhi::TextureHandle mpColorTarget;
		nvrhi::TextureHandle mpDepthTarget;
		nvrhi::FramebufferHandle mpScreenFramebuffer;

		// Current target, the position counts from the top left
		cFrameBufferNVRHI *mpFrameBuffer;
		/** NULL if nothing can be drawn */
		nvrhi::FramebufferHandle mpCurrentTarget;
		unsigned int mlTargetLayout;
		unsigned char mlAlphaTargets;
		cVector2l mvFrameBufferPos;
		cVector2l mvFrameBufferSize;
		cVector2l mvFrameBufferTotalSize;
		unsigned char mlDrawTargets;

		// Shared resources
		nvrhi::BindingLayoutHandle mpBindingLayout;
		nvrhi::BufferHandle mvConstantBuffers[eConstantBuffer_LastEnum];
		nvrhi::BufferHandle mpNullVertices;
		cGeometrySlice mNullSlice;
		nvrhi::TextureHandle mpBlackTexture;
		nvrhi::TextureHandle mpBlackCube;
		nvrhi::TextureHandle mpBlackVolume;
		nvrhi::TextureHandle mpWhiteDepth;
		nvrhi::SamplerHandle mpDefaultSampler;
		nvrhi::SamplerHandle mpCompareSampler;
		cShaderStageNVRHI mFixedVertexStage;
		std::map<unsigned int, cShaderStageNVRHI> m_mapFixedFragmentStages;

		// Present pass
		cShaderStageNVRHI mPresentVertexStage;
		cShaderStageNVRHI mPresentFragmentStage;
		nvrhi::BindingLayoutHandle mpPresentLayout;
		nvrhi::BufferHandle mpPresentConstants;
		nvrhi::BindingSetHandle mpPresentBindings;
		nvrhi::GraphicsPipelineHandle mpPresentPipeline;
		nvrhi::Format mPresentFormat;

		// Caches
		std::unordered_map<cPipelineState, nvrhi::GraphicsPipelineHandle,
							cMemoryHash<cPipelineState>, cMemoryEqual<cPipelineState> > m_mapPipelines;
		std::unordered_map<cBindingKey, cCachedBindingSet,
							cMemoryHash<cBindingKey>, cMemoryEqual<cBindingKey> > m_mapBindingSets;
		std::unordered_map<unsigned int, nvrhi::InputLayoutHandle> m_mapInputLayouts;
		std::map<std::vector<int>, unsigned int> m_mapTargetLayouts;
		std::map<std::vector<float>, nvrhi::SamplerHandle> m_mapSamplers;

		// State
		cPipelineState mState;
		int mlStencilRef;
		bool mbPolygonOffset;
		bool mbScissor;
		nvrhi::Rect mScissorRect;

		cColor mClearColor;
		float mfClearDepth;
		int mlClearStencil;

		cVertexStateNVRHI mVertexState;
		cVertexStateNVRHI mWrittenVertexState;
		cFragmentStateNVRHI mFragmentState;
		cFragmentStateNVRHI mWrittenFragmentState;
		// Constant buffers have no data in a new command list.
		bool mbConstantsLost;
		const cGpuProgramNVRHI *mpWrittenProgram;

		std::vector<cMatrixNVRHI> mvModelView;
		std::vector<cMatrixNVRHI> mvProjection;
		cPlanef mvClipPlanes[kMaxClipPlanes];

		unsigned int mlActiveUnit;
		cTextureUnit mvUnits[kMaxTextureUnits];
		cGpuProgramNVRHI *mpProgram;

		cVertexArraysNVRHI mBoundArrays;
		cVertexBufferNVRHI *mpBoundBuffer;
		bool mbBoundArraysOutdated;

		// Batch
		tFloatVec mvBatchVertices;
		tUIntVec mvBatchIndices;
		tUIntVec mvTempIndices;
	};

};
#endif // HPL_LOWLEVELGRAPHICS_NVRHI_H
