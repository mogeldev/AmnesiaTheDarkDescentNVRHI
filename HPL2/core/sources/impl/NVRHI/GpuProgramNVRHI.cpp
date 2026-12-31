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

#include "GpuProgramNVRHI.h"

#include "LowLevelGraphicsNVRHI.h"

#include "system/LowLevelSystem.h"
#include "system/Platform.h"
#include "system/String.h"

#include <cstring>

namespace hpl {

	//////////////////////////////////////////////////////////////////////////
	// SHADER STAGE
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	bool cShaderStageNVRHI::Create(nvrhi::IDevice *apDevice, const std::string &asName, const std::string &asSource, bool abVertex, std::string &asError)
	{
		std::vector<uint32_t> vCode;
		if(!CompileShaderNVRHI(asSource, abVertex, vCode, asError)) return false;

		nvrhi::ShaderDesc desc;
		desc.shaderType = abVertex ? nvrhi::ShaderType::Vertex : nvrhi::ShaderType::Pixel;
		desc.debugName = asName;
		desc.entryName = "main";
		mpShader = apDevice->createShader(desc, vCode.data(), vCode.size()*4);
		if(mpShader && !abVertex)
		{
			nvrhi::ShaderSpecialization constant = nvrhi::ShaderSpecialization::UInt32(0, 1);
			mpAlphaTestShader = apDevice->createShaderSpecialization(mpShader, &constant, 1);
		}
		if(!mpShader || (!abVertex && !mpAlphaTestShader))
		{
			asError = "the device could not create the shader";
			return false;
		}
		return true;
	}

	//-----------------------------------------------------------------------

	bool cShaderStageNVRHI::CreateFromGame(nvrhi::IDevice *apDevice, const std::string &asName, const std::string &asSource, bool abVertex, std::string &asError)
	{
		cTranslatedShaderNVRHI translated;
		if(!TranslateShaderNVRHI(asSource, abVertex, translated, asError)) return false;
		if(translated.mlUniformSize > klMaxUniformSize)
		{
			asError = "too many uniforms";
			return false;
		}
		if(!Create(apDevice, asName, translated.msSource, abVertex, asError)) return false;

		if(!abVertex)
		{
			// Shadow maps have no color target, the outputs become normal variables there.
			std::string sSource = translated.msSource;
			for(int i=0; i<4; ++i)
			{
				const std::string sLayout = "layout(location = " + std::to_string(i) + ") out ";
				const size_t lPos = sSource.find(sLayout + "vec4 hplOutColor");
				if(lPos != std::string::npos) sSource.erase(lPos, sLayout.size());
			}
			cShaderStageNVRHI depthStage;
			if(!depthStage.Create(apDevice, asName + " depth", sSource, false, asError)) return false;
			mpDepthShader = depthStage.mpShader;
			mpDepthAlphaTestShader = depthStage.mpAlphaTestShader;
		}

		mvSamplers = translated.mvSamplers;
		mvUniforms = translated.mvUniforms;
		mlTargets = translated.mlTargets;
		return true;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// SHADER
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cGpuShaderNVRHI::cGpuShaderNVRHI(const tString& asName, eGpuShaderType aType, cLowLevelGraphicsNVRHI *apGraphics)
		: iGpuShader(asName, _W(""), aType, eGpuProgramFormat_GLSL)
	{
		mpGraphics = apGraphics;
	}

	//-----------------------------------------------------------------------

	bool cGpuShaderNVRHI::CreateFromFile(const tWString& asFile, const tString& asEntry, bool abPrintInfoIfFail)
	{
		if(!cPlatform::FileExists(asFile))
		{
			Error("Could not open file %s\n", cString::To8Char(asFile).c_str());
			return false;
		}
		SetFullPath(asFile);

		std::string sData(cPlatform::GetFileSize(asFile), '\0');
		if(!sData.empty()) cPlatform::CopyFileToBuffer(asFile, &sData[0], (unsigned long)sData.size());
		return CreateFromString(sData.c_str(), asEntry, abPrintInfoIfFail);
	}

	//-----------------------------------------------------------------------

	bool cGpuShaderNVRHI::CreateFromString(const char *apStringData, const tString& asEntry, bool abPrintInfoIfFail)
	{
		std::string sError;
		if(mStage.CreateFromGame(mpGraphics->GetDevice(), msName, apStringData, mShaderType == eGpuShaderType_Vertex, sError)) return true;

		// The message can be longer than the buffer of the log functions.
		if(abPrintInfoIfFail) Error("Failed to compile shader '%s' for Vulkan: %.900s\n", msName.c_str(), sError.c_str());
		return false;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PROGRAM
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	cGpuProgramNVRHI::cGpuProgramNVRHI(const tString& asName, cLowLevelGraphicsNVRHI *apGraphics)
		: iGpuProgram(asName, eGpuProgramFormat_GLSL)
	{
		mpGraphics = apGraphics;
		mbLinked = false;
		mvUniformsDirty[0] = mvUniformsDirty[1] = true;
	}

	//-----------------------------------------------------------------------

	cGpuProgramNVRHI::~cGpuProgramNVRHI()
	{
		mpGraphics->OnProgramDestroyed(this);
	}

	//-----------------------------------------------------------------------

	bool cGpuProgramNVRHI::Link()
	{
		for(int i=0; i<eGpuShaderType_LastEnum; ++i)
		{
			if(mpShader[i] == NULL)
			{
				Error("Failed to link program '%s', it needs two shaders\n", msName.c_str());
				return false;
			}
			mvStages[i] = static_cast<cGpuShaderNVRHI*>(mpShader[i])->GetStage();
			mvUniformData[i].assign(klMaxUniformSize, 0);
			mvUniformsDirty[i] = true;
			if(!mvStages[i].mpShader) return false;
		}

		// The units come from the preprocessor of the engine. Without one it is 0, as in OpenGL.
		iGpuShader *pFragment = mpShader[eGpuShaderType_Fragment];
		const std::vector<cShaderSamplerNVRHI> &vSamplers = mvStages[eGpuShaderType_Fragment].mvSamplers;
		mvSamplerUnits.assign(vSamplers.size(), 0);
		for(size_t i=0; i<vSamplers.size(); ++i)
			for(int j=0; j<pFragment->GetSamplerUnitNum(); ++j)
				if(pFragment->GetSamplerUnit(j)->msName == vSamplers[i].msName) mvSamplerUnits[i] = pFragment->GetSamplerUnit(j)->mlUnit;

		mbLinked = true;
		return true;
	}

	//-----------------------------------------------------------------------

	void cGpuProgramNVRHI::Bind()
	{
		mpGraphics->BindProgram(this);
	}

	void cGpuProgramNVRHI::UnBind()
	{
		// This also unbinds other programs, the OpenGL backend does the same.
		mpGraphics->BindProgram(NULL);
	}

	//-----------------------------------------------------------------------

	bool cGpuProgramNVRHI::SetSamplerToUnit(const tString& asSamplerName, int alUnit)
	{
		const std::vector<cShaderSamplerNVRHI> &vSamplers = mvStages[eGpuShaderType_Fragment].mvSamplers;
		for(size_t i=0; i<mvSamplerUnits.size(); ++i)
		{
			if(vSamplers[i].msName != asSamplerName) continue;
			mvSamplerUnits[i] = alUnit;
			mpGraphics->BindProgram(NULL);
			return true;
		}
		return false;
	}

	//-----------------------------------------------------------------------

	int cGpuProgramNVRHI::GetVariableId(const tString& asName)
	{
		for(size_t i=0; i<mvVariables.size(); ++i)
			if(mvVariables[i].msName == asName) return (int)i;

		cVariable variable = FindVariable(asName);
		if(!variable.IsValid()) return -1;
		mvVariables.push_back(variable);
		return (int)mvVariables.size()-1;
	}

	bool cGpuProgramNVRHI::GetVariableAsId(const tString& asName, int alId)
	{
		if(alId < 0) return false;
		for(size_t i=0; i<mvVariables.size(); ++i)
			if(mvVariables[i].msName == asName) return (int)i == alId;

		cVariable variable = FindVariable(asName);
		if(!variable.IsValid()) return false;
		if(alId >= (int)mvVariables.size())		mvVariables.resize(alId+1);
		else if(mvVariables[alId].IsValid())	return false;
		mvVariables[alId] = variable;
		return true;
	}

	//-----------------------------------------------------------------------

	bool cGpuProgramNVRHI::SetInt(int alVarId, int alX)
	{
		return Write(alVarId, &alX, 1, true);
	}

	bool cGpuProgramNVRHI::SetFloat(int alVarId, float afX)
	{
		return Write(alVarId, &afX, 1, false);
	}

	bool cGpuProgramNVRHI::SetVec2f(int alVarId, float afX,float afY)
	{
		const float vData[2] = {afX, afY};
		return Write(alVarId, vData, 2, false);
	}

	bool cGpuProgramNVRHI::SetVec3f(int alVarId, float afX,float afY,float afZ)
	{
		const float vData[3] = {afX, afY, afZ};
		return Write(alVarId, vData, 3, false);
	}

	bool cGpuProgramNVRHI::SetVec4f(int alVarId, float afX,float afY,float afZ, float afW)
	{
		const float vData[4] = {afX, afY, afZ, afW};
		return Write(alVarId, vData, 4, false);
	}

	bool cGpuProgramNVRHI::SetMatrixf(int alVarId, const cMatrixf& aMtx)
	{
		// Rows in the engine, columns in the shader
		float vData[16];
		for(int row=0; row<4; ++row)
			for(int col=0; col<4; ++col) vData[col*4 + row] = aMtx.m[row][col];
		return Write(alVarId, vData, 16, false);
	}

	bool cGpuProgramNVRHI::SetMatrixf(int alVarId, eGpuShaderMatrix aType, eGpuShaderMatrixOp aOp)
	{
		// The shaders read the matrices of the state themselves.
		return false;
	}

	//-----------------------------------------------------------------------

	cGpuProgramNVRHI::cVariable cGpuProgramNVRHI::FindVariable(const tString& asName) const
	{
		cVariable variable;
		variable.msName = asName;
		for(int i=0; i<eGpuShaderType_LastEnum; ++i)
			for(size_t j=0; j<mvStages[i].mvUniforms.size(); ++j)
				if(mvStages[i].mvUniforms[j].msName == asName) variable.mvIndex[i] = (int)j;
		return variable;
	}

	//-----------------------------------------------------------------------

	bool cGpuProgramNVRHI::Write(int alVarId, const void *apData, int alComponents, bool abInteger)
	{
		if(alVarId < 0 || alVarId >= (int)mvVariables.size()) return false;

		// Setting a value binds the program in the OpenGL backend too.
		mpGraphics->BindProgram(this);

		for(int i=0; i<eGpuShaderType_LastEnum; ++i)
		{
			const int lIndex = mvVariables[alVarId].mvIndex[i];
			if(lIndex < 0) continue;
			const cShaderUniformNVRHI &uniform = mvStages[i].mvUniforms[lIndex];
			// OpenGL ignores values of the wrong type too.
			if(uniform.mlComponents != alComponents || uniform.mbInteger != abInteger) continue;

			unsigned char *pDest = &mvUniformData[i][uniform.mlOffset];
			if(memcmp(pDest, apData, alComponents*4) == 0) continue;
			memcpy(pDest, apData, alComponents*4);
			mvUniformsDirty[i] = true;
		}
		return true;
	}

	//-----------------------------------------------------------------------

}
