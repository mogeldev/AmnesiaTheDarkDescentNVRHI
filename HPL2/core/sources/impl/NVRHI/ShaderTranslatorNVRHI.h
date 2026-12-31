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

#ifndef HPL_SHADER_TRANSLATOR_NVRHI_H
#define HPL_SHADER_TRANSLATOR_NVRHI_H

#include <cstdint>
#include <string>
#include <vector>

namespace hpl {

	enum eShaderSamplerNVRHI
	{
		eShaderSamplerNVRHI_1D,
		eShaderSamplerNVRHI_2D,
		eShaderSamplerNVRHI_Rect,
		eShaderSamplerNVRHI_Shadow,
		eShaderSamplerNVRHI_CubeMap,
		eShaderSamplerNVRHI_3D
	};

	/** The slot is the binding in the shader, not the texture unit. The unit is only known when a program is linked. */
	struct cShaderSamplerNVRHI
	{
		std::string msName;
		eShaderSamplerNVRHI mType;
		int mlSlot;
	};

	struct cShaderUniformNVRHI
	{
		std::string msName;
		int mlOffset;
		/** Number of floats or integers, 9 for a mat3 and 16 for a mat4 */
		int mlComponents;
		int mlArraySize;
		bool mbInteger;
	};

	struct cTranslatedShaderNVRHI
	{
		/** Vulkan GLSL */
		std::string msSource;
		/** Only what the code really uses, the same as the active variables in OpenGL */
		std::vector<cShaderSamplerNVRHI> mvSamplers;
		std::vector<cShaderUniformNVRHI> mvUniforms;
		int mlUniformSize = 0;
		/** Bit per color target that a fragment shader writes */
		unsigned int mlTargets = 0;
	};

	/** Most textures that one shader can use */
	const int klMaxShaderSamplers = 8;

	/**
	 * Turns the GLSL 1.20 of the game into Vulkan GLSL. The shaders are part of the game data and
	 * the preprocessor of the engine makes many variants of them, so this happens while loading.
	 */
	bool TranslateShaderNVRHI(const std::string &asSource, bool abVertex, cTranslatedShaderNVRHI &aResult, std::string &asError);

	/** Compiles Vulkan GLSL to SPIR-V. */
	bool CompileShaderNVRHI(const std::string &asSource, bool abVertex, std::vector<uint32_t> &avCode, std::string &asError);

};
#endif // HPL_SHADER_TRANSLATOR_NVRHI_H
