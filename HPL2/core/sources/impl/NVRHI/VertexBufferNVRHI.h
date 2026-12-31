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

#ifndef HPL_VERTEXBUFFER_NVRHI_H
#define HPL_VERTEXBUFFER_NVRHI_H

#include "GeometryHeapNVRHI.h"

#include "impl/VertexBufferOpenGL.h"

#include <nvrhi/nvrhi.h>

namespace hpl {

	class cLowLevelGraphicsNVRHI;

	//---------------------------------------------------

	/** Location of the vertex attributes in all vertex stages, see ShaderTranslatorNVRHI.cpp */
	enum eVertexAttributeNVRHI
	{
		eVertexAttributeNVRHI_Position,
		eVertexAttributeNVRHI_Normal,
		eVertexAttributeNVRHI_Color,
		eVertexAttributeNVRHI_TexCoord0,
		eVertexAttributeNVRHI_TexCoord1,
		eVertexAttributeNVRHI_TexCoord2,
		eVertexAttributeNVRHI_LastEnum
	};

	/** The arrays that the vertices of a draw call come from, always floats */
	struct cVertexArraysNVRHI
	{
		cGeometrySlice mvSlices[eVertexAttributeNVRHI_LastEnum];
		// Number of floats, 0 if the attribute has no array
		unsigned char mvElements[eVertexAttributeNVRHI_LastEnum] = {};
		// Bytes from one vertex to the next, 0 if the array is packed
		unsigned int mlStride = 0;

		void Set(int alAttribute, const cGeometrySlice &aSlice, int alElements)
		{
			mvSlices[alAttribute] = aSlice;
			mvElements[alAttribute] = (unsigned char)alElements;
		}
	};

	//---------------------------------------------------

	/** The base class only has the data in main memory, nothing of it uses OpenGL. */
	class cVertexBufferNVRHI : public iVertexBufferOpenGL
	{
	public:
		cVertexBufferNVRHI(cLowLevelGraphicsNVRHI* apGraphics, eVertexBufferType aType,
							eVertexBufferDrawType aDrawType,eVertexBufferUsageType aUsageType,
							int alReserveVtxSize,int alReserveIdxSize);
		~cVertexBufferNVRHI();

		void UpdateData(tVertexElementFlag aTypes, bool abIndices);

		void Draw(eVertexBufferDrawType aDrawType = eVertexBufferDrawType_LastEnum);
		void DrawIndices(unsigned int *apIndices, int alCount,
						eVertexBufferDrawType aDrawType = eVertexBufferDrawType_LastEnum);

		void Bind();
		void UnBind();

		iVertexBuffer* CreateCopy(	eVertexBufferType aType, eVertexBufferUsageType aUsageType,
									tVertexElementFlag alVtxToCopy);

		///// NVRHI Specific ////////////////////////////

		/** Quads and loops do not exist in Vulkan. \return The kind of primitives that the new indices are for */
		static nvrhi::PrimitiveType ConvertIndices(eVertexBufferDrawType aType, const unsigned int *apIndices, int alCount, tUIntVec &avDest);

	protected:
		void CompileSpecific();
		iVertexBufferOpenGL* CreateDataCopy(tVertexElementFlag aFlags, eVertexBufferDrawType aDrawType,
											eVertexBufferUsageType aUsageType,
											int alReserveVtxSize,int alReserveIdxSize);

	private:
		/**
		 * One array on the GPU. Static data stays there. Data that changes often is
		 * written again for every frame in which it is used.
		 */
		struct cGpuArray
		{
			cGeometrySlice mSlice;
			unsigned int mlFrame = 0;
		};

		bool IsDynamic(){ return mUsageType != eVertexBufferUsageType_Static; }
		void UploadStatic(cGpuArray &aArray, const void *apData, size_t alSize);
		const cGeometrySlice& GetSlice(cGpuArray &aArray, const void *apData, size_t alSize);
		/** \return The data as floats, mvTempFloats is used if it has to be converted */
		const float* GetFloats(cVtxBufferGLElementArray *apElement);

		cLowLevelGraphicsNVRHI *mpGraphics;
		bool mbCompiled;

		cGpuArray mvArrays[eVertexBufferElement_LastEnum];
		cGpuArray mIndices;
		// The indices as they are drawn
		tUIntVec mvDrawIndices;
		nvrhi::PrimitiveType mPrimitive;
		tFloatVec mvTempFloats;
	};

};
#endif // HPL_VERTEXBUFFER_NVRHI_H
