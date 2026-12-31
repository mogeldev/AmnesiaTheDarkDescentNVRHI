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

#ifndef HPL_GPU_PROGRAM_NVRHI_H
#define HPL_GPU_PROGRAM_NVRHI_H

#include "ShaderTranslatorNVRHI.h"

#include "graphics/GPUProgram.h"
#include "graphics/GPUShader.h"

#include <nvrhi/nvrhi.h>

#include <string>
#include <vector>

namespace hpl {

	class cLowLevelGraphicsNVRHI;

	//---------------------------------------------------

	/** Room for the uniforms of one stage */
	const int klMaxUniformSize = 512;

	/** One stage on the GPU with the places of its uniforms and textures */
	struct cShaderStageNVRHI
	{
		/** \param asSource Vulkan GLSL */
		bool Create(nvrhi::IDevice *apDevice, const std::string &asName, const std::string &asSource, bool abVertex, std::string &asError);
		/** \param asSource GLSL 1.20 as in the game data */
		bool CreateFromGame(nvrhi::IDevice *apDevice, const std::string &asName, const std::string &asSource, bool abVertex, std::string &asError);

		nvrhi::ShaderHandle mpShader;
		/** Fragment stages only, the same with alpha test */
		nvrhi::ShaderHandle mpAlphaTestShader;
		/** Fragment stages of the game only, the same two for targets without colors */
		nvrhi::ShaderHandle mpDepthShader;
		nvrhi::ShaderHandle mpDepthAlphaTestShader;
		std::vector<cShaderSamplerNVRHI> mvSamplers;
		std::vector<cShaderUniformNVRHI> mvUniforms;
		/** Bit per color target that a fragment stage writes */
		unsigned int mlTargets = 1;
	};

	//---------------------------------------------------

	class cGpuShaderNVRHI : public iGpuShader
	{
	public:
		cGpuShaderNVRHI(const tString& asName, eGpuShaderType aType, cLowLevelGraphicsNVRHI *apGraphics);

		bool Reload(){ return false; }
		void Unload(){}
		void Destroy(){}

		bool SamplerNeedsTextureUnitSetup(){ return true; }

		bool CreateFromFile(const tWString& asFile, const tString& asEntry="main", bool abPrintInfoIfFail=true);
		bool CreateFromString(const char *apStringData, const tString& asEntry="main", bool abPrintInfoIfFail=true);

		///// NVRHI Specific ////////////////////////////

		const cShaderStageNVRHI& GetStage() const { return mStage; }

	private:
		cLowLevelGraphicsNVRHI *mpGraphics;
		cShaderStageNVRHI mStage;
	};

	//---------------------------------------------------

	class cGpuProgramNVRHI : public iGpuProgram
	{
	public:
		cGpuProgramNVRHI(const tString& asName, cLowLevelGraphicsNVRHI *apGraphics);
		~cGpuProgramNVRHI();

		bool Link();

		void Bind();
		void UnBind();

		bool CanAccessAPIMatrix(){ return true; }

		bool SetSamplerToUnit(const tString& asSamplerName, int alUnit);

		int GetVariableId(const tString& asName);
		bool GetVariableAsId(const tString& asName, int alId);

		bool SetInt(int alVarId, int alX);
		bool SetFloat(int alVarId, float afX);
		bool SetVec2f(int alVarId, float afX,float afY);
		bool SetVec3f(int alVarId, float afX,float afY,float afZ);
		bool SetVec4f(int alVarId, float afX,float afY,float afZ, float afW);
		bool SetMatrixf(int alVarId, const cMatrixf& aMtx);
		bool SetMatrixf(int alVarId, eGpuShaderMatrix aType, eGpuShaderMatrixOp aOp);

		///// NVRHI Specific ////////////////////////////

		/** \param alStage eGpuShaderType */
		const cShaderStageNVRHI& GetStage(int alStage) const { return mvStages[alStage]; }
		const unsigned char* GetUniformData(int alStage) const { return mvUniformData[alStage].data(); }
		/** The texture unit of each sampler in the fragment stage */
		const std::vector<int>& GetSamplerUnits() const { return mvSamplerUnits; }
		bool IsLinked() const { return mbLinked; }

		/** Set when the uniform data changed since the last draw */
		bool mvUniformsDirty[eGpuShaderType_LastEnum];

	private:
		struct cVariable
		{
			tString msName;
			/** Index in the uniforms of each stage, -1 if the stage does not have it */
			int mvIndex[eGpuShaderType_LastEnum] = {-1, -1};
			bool IsValid() const { return mvIndex[0] >= 0 || mvIndex[1] >= 0; }
		};

		cVariable FindVariable(const tString& asName) const;
		bool Write(int alVarId, const void *apData, int alComponents, bool abInteger);

		cLowLevelGraphicsNVRHI *mpGraphics;
		bool mbLinked;

		// Copies, because the shaders can be destroyed before the program
		cShaderStageNVRHI mvStages[eGpuShaderType_LastEnum];
		std::vector<unsigned char> mvUniformData[eGpuShaderType_LastEnum];
		std::vector<int> mvSamplerUnits;
		std::vector<cVariable> mvVariables;
	};

};
#endif // HPL_GPU_PROGRAM_NVRHI_H
