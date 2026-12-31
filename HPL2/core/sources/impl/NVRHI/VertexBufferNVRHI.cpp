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

#include "VertexBufferNVRHI.h"

#include "LowLevelGraphicsNVRHI.h"

#include "system/LowLevelSystem.h"

#include <cstring>

namespace hpl {

	/** \return The location in the shaders, -1 if they do not have it */
	static int GetAttribute(eVertexBufferElement aElement)
	{
		switch(aElement)
		{
		case eVertexBufferElement_Position:			return eVertexAttributeNVRHI_Position;
		case eVertexBufferElement_Normal:			return eVertexAttributeNVRHI_Normal;
		case eVertexBufferElement_Color0:			return eVertexAttributeNVRHI_Color;
		case eVertexBufferElement_Texture0:			return eVertexAttributeNVRHI_TexCoord0;
		case eVertexBufferElement_Texture1Tangent:
		case eVertexBufferElement_Texture1:			return eVertexAttributeNVRHI_TexCoord1;
		case eVertexBufferElement_Texture2:			return eVertexAttributeNVRHI_TexCoord2;
		default:									return -1;
		}
	}

	//////////////////////////////////////////////////////////////////////////
	// CONSTRUCTORS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cVertexBufferNVRHI::cVertexBufferNVRHI(cLowLevelGraphicsNVRHI* apGraphics, eVertexBufferType aType,
											eVertexBufferDrawType aDrawType,eVertexBufferUsageType aUsageType,
											int alReserveVtxSize,int alReserveIdxSize) :
	iVertexBufferOpenGL(apGraphics, aType, aDrawType, aUsageType, alReserveVtxSize, alReserveIdxSize)
	{
		mpGraphics = apGraphics;
		mbCompiled = false;
		mbTangents = false;
		mPrimitive = nvrhi::PrimitiveType::TriangleList;
	}

	//-----------------------------------------------------------------------

	cVertexBufferNVRHI::~cVertexBufferNVRHI()
	{
		mpGraphics->OnVertexBufferDestroyed(this);
		if(IsDynamic()) return;
		for(cGpuArray &array : mvArrays) mpGraphics->GetGeometryHeap()->Free(array.mSlice);
		mpGraphics->GetGeometryHeap()->Free(mIndices.mSlice);
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PUBLIC METHODS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cVertexBufferNVRHI::UpdateData(tVertexElementFlag aTypes, bool abIndices)
	{
		if(!mbCompiled) return;

		for(cVtxBufferGLElementArray *pElement : mvElementArrays)
		{
			if((aTypes & pElement->mFlag) == 0) continue;
			cGpuArray &array = mvArrays[pElement->mType];
			if(IsDynamic())					array.mlFrame = 0;
			else if(pElement->Size() > 0)	UploadStatic(array, GetFloats(pElement), pElement->Size()*sizeof(float));
		}

		if(abIndices)
		{
			mPrimitive = ConvertIndices(mDrawType, mvIndexArray.data(), (int)mvIndexArray.size(), mvDrawIndices);
			if(IsDynamic())	mIndices.mlFrame = 0;
			else			UploadStatic(mIndices, mvDrawIndices.data(), mvDrawIndices.size()*sizeof(unsigned int));
		}

		mpGraphics->OnVertexBufferChanged(this);
	}

	//-----------------------------------------------------------------------

	void cVertexBufferNVRHI::Draw(eVertexBufferDrawType aDrawType)
	{
		const eVertexBufferDrawType drawType = aDrawType == eVertexBufferDrawType_LastEnum ? mDrawType : aDrawType;
		int lCount = mlElementNum < 0 ? GetIndexNum() : mlElementNum;

		// The indices on the GPU are for the whole buffer and its own kind of primitive.
		if(drawType != mDrawType || (drawType == eVertexBufferDrawType_LineLoop && lCount != GetIndexNum()))
		{
			DrawIndices(mvIndexArray.data(), lCount, drawType);
			return;
		}

		if(drawType == eVertexBufferDrawType_Quad)				lCount = lCount/4*6;
		else if(drawType == eVertexBufferDrawType_QuadStrip)	lCount = (lCount/2-1)*6;
		else if(drawType == eVertexBufferDrawType_LineLoop)		lCount = (int)mvDrawIndices.size();
		if(lCount <= 0 || lCount > (int)mvDrawIndices.size()) return;

		mpGraphics->DrawBoundArrays(mPrimitive, GetSlice(mIndices, mvDrawIndices.data(), mvDrawIndices.size()*sizeof(unsigned int)), lCount);
	}

	//-----------------------------------------------------------------------

	void cVertexBufferNVRHI::DrawIndices(unsigned int *apIndices, int alCount, eVertexBufferDrawType aDrawType)
	{
		mpGraphics->DrawBoundArrays(aDrawType == eVertexBufferDrawType_LastEnum ? mDrawType : aDrawType, apIndices, alCount);
	}

	//-----------------------------------------------------------------------

	void cVertexBufferNVRHI::Bind()
	{
		cVertexArraysNVRHI arrays;
		for(cVtxBufferGLElementArray *pElement : mvElementArrays)
		{
			const int lAttribute = GetAttribute(pElement->mType);
			if(!mbCompiled || lAttribute < 0 || pElement->Size() == 0) continue;
			if(pElement->mlElementNum < 2 || pElement->mlElementNum > 4) continue;

			cGpuArray &array = mvArrays[pElement->mType];
			// Only convert the data if it is really written.
			const bool bWrite = IsDynamic() && array.mlFrame != mpGraphics->GetFrame();
			const cGeometrySlice &slice = GetSlice(array, bWrite ? GetFloats(pElement) : NULL, pElement->Size()*sizeof(float));
			if(slice.IsValid()) arrays.Set(lAttribute, slice, pElement->mlElementNum);
		}
		mpGraphics->BindVertexArrays(this, arrays);
	}

	void cVertexBufferNVRHI::UnBind()
	{
		mpGraphics->BindVertexArrays(NULL, cVertexArraysNVRHI());
	}

	//-----------------------------------------------------------------------

	iVertexBuffer* cVertexBufferNVRHI::CreateCopy(	eVertexBufferType aType, eVertexBufferUsageType aUsageType,
													tVertexElementFlag alVtxToCopy)
	{
		if(alVtxToCopy == eFlagBit_All) alVtxToCopy = mVertexFlags;

		cVertexBufferNVRHI *pCopy = hplNew( cVertexBufferNVRHI, (mpGraphics, aType, mDrawType, aUsageType, GetVertexNum(), GetIndexNum()) );
		for(cVtxBufferGLElementArray *pSrc : mvElementArrays)
		{
			if((pSrc->mFlag & alVtxToCopy) == 0) continue;
			pCopy->CreateElementArray(pSrc->mType, pSrc->mFormat, pSrc->mlElementNum, pSrc->mlProgramVarIndex);
			cVtxBufferGLElementArray *pDest = pCopy->GetElementArray(pSrc->mType);
			pDest->Resize(pSrc->Size());
			if(pSrc->Size() > 0)
				memcpy(pDest->GetArrayPtr(), pSrc->GetArrayPtr(), pSrc->Size() * GetVertexFormatByteSize(pSrc->mFormat));
		}
		pCopy->mvIndexArray = mvIndexArray;
		pCopy->mbTangents = mbTangents;
		pCopy->mbHasShadowDouble = mbHasShadowDouble;
		pCopy->Compile(0);
		return pCopy;
	}

	//-----------------------------------------------------------------------

	nvrhi::PrimitiveType cVertexBufferNVRHI::ConvertIndices(eVertexBufferDrawType aType, const unsigned int *apIndices, int alCount, tUIntVec &avDest)
	{
		avDest.clear();
		switch(aType)
		{
		case eVertexBufferDrawType_Quad:
			avDest.reserve(alCount/4*6);
			for(int i=0; i+3<alCount; i+=4)
			{
				const unsigned int vTriangles[6] = { apIndices[i], apIndices[i+1], apIndices[i+2], apIndices[i], apIndices[i+2], apIndices[i+3] };
				avDest.insert(avDest.end(), vTriangles, vTriangles+6);
			}
			return nvrhi::PrimitiveType::TriangleList;

		case eVertexBufferDrawType_QuadStrip:
			for(int i=0; i+3<alCount; i+=2)
			{
				const unsigned int vTriangles[6] = { apIndices[i], apIndices[i+1], apIndices[i+3], apIndices[i], apIndices[i+3], apIndices[i+2] };
				avDest.insert(avDest.end(), vTriangles, vTriangles+6);
			}
			return nvrhi::PrimitiveType::TriangleList;

		default:
			if(alCount > 0) avDest.assign(apIndices, apIndices+alCount);
			break;
		}

		switch(aType)
		{
		case eVertexBufferDrawType_TriStrip:	return nvrhi::PrimitiveType::TriangleStrip;
		case eVertexBufferDrawType_TriFan:		return nvrhi::PrimitiveType::TriangleFan;
		case eVertexBufferDrawType_Line:		return nvrhi::PrimitiveType::LineList;
		case eVertexBufferDrawType_LineLoop:
			if(alCount > 0) avDest.push_back(apIndices[0]);
			return nvrhi::PrimitiveType::LineStrip;
		case eVertexBufferDrawType_LineStrip:	return nvrhi::PrimitiveType::LineStrip;
		default:								return nvrhi::PrimitiveType::TriangleList;
		}
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PRIVATE METHODS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	void cVertexBufferNVRHI::CompileSpecific()
	{
		mbCompiled = true;
		UpdateData(mVertexFlags, true);
	}

	//-----------------------------------------------------------------------

	iVertexBufferOpenGL* cVertexBufferNVRHI::CreateDataCopy(tVertexElementFlag aFlags, eVertexBufferDrawType aDrawType,
															eVertexBufferUsageType aUsageType,
															int alReserveVtxSize,int alReserveIdxSize)
	{
		return hplNew( cVertexBufferNVRHI, (mpGraphics, mType, aDrawType, aUsageType, alReserveVtxSize, alReserveIdxSize) );
	}

	//-----------------------------------------------------------------------

	void cVertexBufferNVRHI::UploadStatic(cGpuArray &aArray, const void *apData, size_t alSize)
	{
		if(aArray.mSlice.mlSize < alSize)
		{
			mpGraphics->GetGeometryHeap()->Free(aArray.mSlice);
			aArray.mSlice = mpGraphics->GetGeometryHeap()->Alloc(alSize);
		}
		if(alSize == 0 || !aArray.mSlice.IsValid()) return;

		// Leaving the copy state puts a barrier between two uploads. Their memory does not overlap, but
		// without it some indices were replaced by the vertices of another buffer (GeForce RTX 2080 Ti).
		nvrhi::ICommandList *pCommandList = mpGraphics->GetCommandList();
		pCommandList->setBufferState(aArray.mSlice.mpBuffer, nvrhi::ResourceStates::VertexBuffer | nvrhi::ResourceStates::IndexBuffer);
		pCommandList->commitBarriers();
		pCommandList->writeBuffer(aArray.mSlice.mpBuffer, apData, alSize, aArray.mSlice.mlOffset);
		mpGraphics->OnUpload(alSize);
	}

	//-----------------------------------------------------------------------

	const cGeometrySlice& cVertexBufferNVRHI::GetSlice(cGpuArray &aArray, const void *apData, size_t alSize)
	{
		if(IsDynamic() && aArray.mlFrame != mpGraphics->GetFrame())
		{
			aArray.mSlice = cGeometrySlice();
			if(alSize > 0) memcpy(mpGraphics->GetGeometryHeap()->AllocTransient(alSize, aArray.mSlice), apData, alSize);
			aArray.mlFrame = mpGraphics->GetFrame();
		}
		return aArray.mSlice;
	}

	//-----------------------------------------------------------------------

	const float* cVertexBufferNVRHI::GetFloats(cVtxBufferGLElementArray *apElement)
	{
		if(apElement->mFormat == eVertexBufferElementFormat_Float) return (const float*)apElement->GetArrayPtr();

		// Only colors and normals are scaled to 1 in OpenGL.
		const bool bScale = apElement->mType == eVertexBufferElement_Color0 || apElement->mType == eVertexBufferElement_Normal;
		mvTempFloats.resize(apElement->Size());
		for(size_t i=0; i<mvTempFloats.size(); ++i)
		{
			if(apElement->mFormat == eVertexBufferElementFormat_Byte)
				mvTempFloats[i] = (float)((const unsigned char*)apElement->GetArrayPtr())[i] * (bScale ? 1.0f/255.0f : 1.0f);
			else
				mvTempFloats[i] = (float)((double)((const int*)apElement->GetArrayPtr())[i] * (bScale ? 1.0/2147483647.0 : 1.0));
		}
		return mvTempFloats.data();
	}

	//-----------------------------------------------------------------------

}
