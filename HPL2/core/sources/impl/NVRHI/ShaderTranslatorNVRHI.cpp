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

#include "ShaderTranslatorNVRHI.h"

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>

#include <cctype>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>

namespace hpl {

	//////////////////////////////////////////////////////////////////////////
	// COMMON SHADER CODE
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	// Everything is rendered with row 0 at the bottom, just like in OpenGL, so window coordinates
	// and copies of the screen need no conversion. Only the final present pass flips the picture.
	static const char *gpVertexHeader = R"(
layout(location = 0) in vec4 hplInPosition;
layout(location = 1) in vec4 hplInNormal;
layout(location = 2) in vec4 hplInColor;
layout(location = 3) in vec4 hplInTexCoord0;
layout(location = 4) in vec4 hplInTexCoord1;
layout(location = 5) in vec4 hplInTexCoord2;

layout(location = 0) out vec4 hplFrontColorOut;
layout(location = 1) out vec4 hplTexCoord[3];

layout(std140, set = 0, binding = 258) uniform hplVertexState
{
	mat4 modelViewProj;
	mat4 modelView;
	mat4 normalMatrix;
	mat4 textureMatrix[3];
	vec4 clipPlane[6];
	vec4 currentColor;
	vec4 currentNormal;
	vec4 currentTexCoord[3];
	// x: bit per vertex attribute that has an array, y: bit per active clip plane
	ivec4 masks;
} hplState;

#define HPL_ATTRIB(idx, array, current) (((hplState.masks.x >> (idx)) & 1) != 0 ? (array) : (current))
#define hplVertex			hplInPosition
#define hplNormal			HPL_ATTRIB(1, hplInNormal, hplState.currentNormal).xyz
#define hplColor			HPL_ATTRIB(2, hplInColor, hplState.currentColor)
#define hplMultiTexCoord0	HPL_ATTRIB(3, hplInTexCoord0, hplState.currentTexCoord[0])
#define hplMultiTexCoord1	HPL_ATTRIB(4, hplInTexCoord1, hplState.currentTexCoord[1])
#define hplMultiTexCoord2	HPL_ATTRIB(5, hplInTexCoord2, hplState.currentTexCoord[2])
#define hplNormalMatrix		mat3(hplState.normalMatrix)
#define hplTransform()		(hplState.modelViewProj * hplVertex)

vec4 hplFrontColor = vec4(1.0);

// Passes with different programs are depth tested against each other.
invariant gl_Position;

void hplFinish()
{
	hplFrontColorOut = clamp(hplFrontColor, 0.0, 1.0);
	// Row 0 is the bottom row and the depth goes from 0 to w instead of -w to w.
	gl_Position.y = -gl_Position.y;
	gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
)";

	static const char *gpFragmentHeader = R"(
layout(std140, set = 0, binding = 259) uniform hplFragmentState
{
	// x: eAlphaTestFunc
	ivec4 alphaFunc;
	vec4 alphaRef;
} hplState;

// Specialized, so that passes without alpha test keep the early depth test
layout(constant_id = 0) const bool hplAlphaTest = false;

// 1D and rectangle textures are 2D textures in Vulkan.
#define hplTexture1D(s, x)			texture(s, vec2(x, 0.5))
#define hplTexture2DRect(s, uv)		texture(s, (uv) / vec2(textureSize(s, 0)))
#define hplShadow2DProj(s, uv)		vec4(texture(s, hplShadowCoord(uv)))

// NVRHI only compares with 'less', the game needs 'less or equal'. Fixed point depth is also
// clamped in OpenGL, so everything behind the far plane is lit.
vec3 hplShadowCoord(vec4 uv)
{
	vec3 coord = uv.xyz / uv.w;
	return vec3(coord.xy, clamp(coord.z, 0.0, 1.0) * 0.9999999);
}

void hplTestAlpha(float a)
{
	a = clamp(a, 0.0, 1.0);
	float r = hplState.alphaRef.x;
	bool pass = true;
	switch(hplState.alphaFunc.x)
	{
	case 0: pass = false; break;
	case 1: pass = a < r; break;
	case 2: pass = a <= r; break;
	case 3: pass = a > r; break;
	case 4: pass = a >= r; break;
	case 5: pass = a == r; break;
	case 6: pass = a != r; break;
	}
	if(!pass) discard;
}
)";

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// TOKENS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	enum eToken
	{
		eToken_Identifier,
		eToken_Other,
		eToken_Space,
		/** Already translated */
		eToken_Done
	};

	struct cToken
	{
		eToken mType;
		std::string msText;
	};

	typedef std::vector<cToken> tTokenVec;

	//-----------------------------------------------------------------------

	static bool IsWordChar(char aC) { return isalnum((unsigned char)aC) || aC == '_'; }

	static void Tokenize(const std::string &asSource, tTokenVec &avTokens)
	{
		const size_t lSize = asSource.size();
		bool bLineStart = true;
		for(size_t i=0; i<lSize; )
		{
			const char c = asSource[i];
			const size_t lStart = i;

			if(c == '\n')
			{
				avTokens.push_back({eToken_Space, "\n"});
				bLineStart = true;
				++i;
			}
			else if(isspace((unsigned char)c))
			{
				while(i<lSize && asSource[i] != '\n' && isspace((unsigned char)asSource[i])) ++i;
				avTokens.push_back({eToken_Space, " "});
			}
			else if(c == '/' && i+1<lSize && asSource[i+1] == '/')
			{
				while(i<lSize && asSource[i] != '\n') ++i;
			}
			else if(c == '/' && i+1<lSize && asSource[i+1] == '*')
			{
				const size_t lEnd = asSource.find("*/", i+2);
				i = lEnd == std::string::npos ? lSize : lEnd+2;
				avTokens.push_back({eToken_Space, " "});
			}
			else if(c == '#' && bLineStart)
			{
				while(i<lSize && asSource[i] != '\n') ++i;
				std::string sLine = asSource.substr(lStart, i-lStart);
				if(!sLine.empty() && sLine.back() == '\r') sLine.pop_back();
				// Both are written again for the new version.
				const size_t lName = sLine.find_first_not_of(" \t", 1);
				if(lName == std::string::npos || (sLine.compare(lName, 7, "version") != 0 && sLine.compare(lName, 9, "extension") != 0))
					avTokens.push_back({eToken_Done, sLine});
			}
			else if(isdigit((unsigned char)c) || (c == '.' && i+1<lSize && isdigit((unsigned char)asSource[i+1])))
			{
				while(i<lSize)
				{
					const char d = asSource[i];
					const bool bExponentSign = (d == '+' || d == '-') && i>lStart && (asSource[i-1] == 'e' || asSource[i-1] == 'E');
					if(!IsWordChar(d) && d != '.' && !bExponentSign) break;
					++i;
				}
				avTokens.push_back({eToken_Other, asSource.substr(lStart, i-lStart)});
				bLineStart = false;
			}
			else if(IsWordChar(c))
			{
				while(i<lSize && IsWordChar(asSource[i])) ++i;
				avTokens.push_back({eToken_Identifier, asSource.substr(lStart, i-lStart)});
				bLineStart = false;
			}
			else
			{
				avTokens.push_back({eToken_Other, std::string(1, c)});
				bLineStart = false;
				++i;
			}
		}
	}

	//-----------------------------------------------------------------------

	/** \return The size of the vector if there is no other token */
	static size_t NextToken(const tTokenVec &avTokens, size_t alPos)
	{
		for(++alPos; alPos<avTokens.size(); ++alPos)
			if(avTokens[alPos].mType != eToken_Space) return alPos;
		return avTokens.size();
	}

	static bool TokenIs(const tTokenVec &avTokens, size_t alPos, const char *apText)
	{
		return alPos < avTokens.size() && avTokens[alPos].msText == apText;
	}

	/** \return The start of each argument and the closing bracket at the end, empty if there is none */
	static std::vector<size_t> FindArguments(const tTokenVec &avTokens, size_t alBracket)
	{
		std::vector<size_t> vStarts(1, alBracket+1);
		int lDepth = 0;
		for(size_t i=alBracket; i<avTokens.size(); ++i)
		{
			const std::string &sText = avTokens[i].msText;
			if(avTokens[i].mType != eToken_Other) continue;
			if(sText == "(" || sText == "[") ++lDepth;
			else if(sText == ")" || sText == "]")
			{
				if(--lDepth > 0) continue;
				// One behind, like the commas
				vStarts.push_back(i+1);
				return vStarts;
			}
			else if(sText == "," && lDepth == 1) vStarts.push_back(i+1);
		}
		return std::vector<size_t>();
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// TYPES
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	struct cSamplerType
	{
		const char *mpTexture;
		const char *mpSampler;
		const char *mpCombined;
	};

	// In the order of eShaderSamplerNVRHI
	static const cSamplerType gvSamplerTypes[] = {
		{"texture2D", "sampler", "sampler2D"},
		{"texture2D", "sampler", "sampler2D"},
		{"texture2D", "sampler", "sampler2D"},
		{"texture2D", "samplerShadow", "sampler2DShadow"},
		{"textureCube", "sampler", "samplerCube"},
		{"texture3D", "sampler", "sampler3D"}
	};

	static bool GetSamplerType(const std::string &asType, eShaderSamplerNVRHI &aType)
	{
		static const std::map<std::string, eShaderSamplerNVRHI> mapTypes = {
			{"sampler1D", eShaderSamplerNVRHI_1D}, {"sampler2D", eShaderSamplerNVRHI_2D},
			{"sampler2DRect", eShaderSamplerNVRHI_Rect}, {"sampler2DShadow", eShaderSamplerNVRHI_Shadow},
			{"samplerCube", eShaderSamplerNVRHI_CubeMap}, {"sampler3D", eShaderSamplerNVRHI_3D}
		};
		auto it = mapTypes.find(asType);
		if(it == mapTypes.end()) return false;
		aType = it->second;
		return true;
	}

	//-----------------------------------------------------------------------

	struct cUniformType
	{
		int mlComponents;
		int mlAlignment;
		int mlSize;
		bool mbInteger;
	};

	/** The std140 layout */
	static bool GetUniformType(const std::string &asType, cUniformType &aType)
	{
		static const std::map<std::string, cUniformType> mapTypes = {
			{"float", {1,4,4,false}}, {"vec2", {2,8,8,false}}, {"vec3", {3,16,12,false}}, {"vec4", {4,16,16,false}},
			{"mat3", {9,16,48,false}}, {"mat4", {16,16,64,false}},
			{"int", {1,4,4,true}}, {"bool", {1,4,4,true}}
		};
		auto it = mapTypes.find(asType);
		if(it == mapTypes.end()) return false;
		aType = it->second;
		return true;
	}

	//-----------------------------------------------------------------------

	/**
	 * Both stages are translated on their own, so a varying has the same location in all shaders.
	 * The first four locations are for the color and the texture coordinates.
	 */
	static int GetVaryingLocation(const std::string &asName)
	{
		static std::mutex mutex;
		static std::map<std::string, int> mapLocations;
		std::lock_guard<std::mutex> lock(mutex);
		return mapLocations.insert(std::make_pair(asName, 4 + (int)mapLocations.size())).first->second;
	}

	//-----------------------------------------------------------------------

	static const char* GetReplacement(const std::string &asName, bool abVertex)
	{
		static const std::map<std::string, const char*> mapVertex = {
			{"gl_Vertex", "hplVertex"}, {"gl_Normal", "hplNormal"}, {"gl_Color", "hplColor"},
			{"gl_MultiTexCoord0", "hplMultiTexCoord0"}, {"gl_MultiTexCoord1", "hplMultiTexCoord1"},
			{"gl_MultiTexCoord2", "hplMultiTexCoord2"}, {"gl_TexCoord", "hplTexCoord"}, {"gl_FrontColor", "hplFrontColor"},
			{"gl_ModelViewProjectionMatrix", "hplState.modelViewProj"}, {"gl_ModelViewMatrix", "hplState.modelView"},
			{"gl_NormalMatrix", "hplNormalMatrix"}, {"ftransform", "hplTransform"}, {"main", "hplMain"}
		};
		static const std::map<std::string, const char*> mapFragment = {
			{"gl_FragColor", "hplFragColor"}, {"gl_FragData", "hplFragData"}, {"gl_TexCoord", "hplTexCoord"},
			{"gl_Color", "hplFrontColor"}, {"texture1D", "hplTexture1D"}, {"texture2DRect", "hplTexture2DRect"},
			{"shadow2DProj", "hplShadow2DProj"}, {"texture2D", "texture"}, {"texture2DProj", "textureProj"},
			{"texture2DLod", "textureLod"}, {"textureCube", "texture"}, {"texture3D", "texture"}, {"main", "hplMain"}
		};
		const std::map<std::string, const char*> &mapNames = abVertex ? mapVertex : mapFragment;
		auto it = mapNames.find(asName);
		return it == mapNames.end() ? NULL : it->second;
	}

	//-----------------------------------------------------------------------

	//////////////////////////////////////////////////////////////////////////
	// PUBLIC FUNCTIONS
	//////////////////////////////////////////////////////////////////////////

	//-----------------------------------------------------------------------

	bool TranslateShaderNVRHI(const std::string &asSource, bool abVertex, cTranslatedShaderNVRHI &aResult, std::string &asError)
	{
		struct cVariable
		{
			std::string msType, msName;
			int mlArraySize;
		};

		aResult = cTranslatedShaderNVRHI();
		tTokenVec vTokens;
		Tokenize(asSource, vTokens);

		std::vector<cVariable> vUniforms, vVaryings;
		std::map<std::string, eShaderSamplerNVRHI> mapSamplers;
		// Which arguments of the functions are samplers
		std::map<std::string, std::vector<bool> > mapFunctions;

		////////////////////////////////
		// Take out the global variables and look for functions with samplers
		int lDepth = 0;
		size_t lLast = vTokens.size();
		for(size_t i=0; i<vTokens.size(); ++i)
		{
			if(vTokens[i].mType == eToken_Space) continue;
			const std::string sText = vTokens[i].msText;
			const size_t lPrevious = lLast;
			lLast = i;

			if(sText == "{") ++lDepth;
			if(sText == "}") --lDepth;
			if(lDepth != 0 || vTokens[i].mType != eToken_Identifier) continue;

			if(sText == "attribute")
			{
				asError = "vertex attributes are not supported";
				return false;
			}

			if(sText == "uniform" || sText == "varying")
			{
				std::vector<cVariable> &vDest = sText == "uniform" ? vUniforms : vVaryings;
				const size_t lType = NextToken(vTokens, i);
				size_t lPos = lType;
				do
				{
					lPos = NextToken(vTokens, lPos);
					if(lPos >= vTokens.size()) break;
					cVariable variable = { vTokens[lType].msText, vTokens[lPos].msText, 0 };
					lPos = NextToken(vTokens, lPos);
					if(TokenIs(vTokens, lPos, "["))
					{
						lPos = NextToken(vTokens, lPos);
						if(lPos < vTokens.size()) variable.mlArraySize = atoi(vTokens[lPos].msText.c_str());
						lPos = NextToken(vTokens, NextToken(vTokens, lPos));
						if(variable.mlArraySize <= 0)
						{
							asError = "unknown size of the array '" + variable.msName + "'";
							return false;
						}
					}
					vDest.push_back(variable);
				}
				while(TokenIs(vTokens, lPos, ","));

				if(!TokenIs(vTokens, lPos, ";"))
				{
					asError = "unknown declaration of a " + sText;
					return false;
				}
				for(size_t j=i; j<=lPos; ++j) vTokens[j] = {eToken_Space, ""};
				i = lPos;
				lLast = vTokens.size();
				continue;
			}

			const size_t lBracket = NextToken(vTokens, i);
			if(!TokenIs(vTokens, lBracket, "(") || lPrevious >= vTokens.size() ||
				vTokens[lPrevious].mType != eToken_Identifier) continue;

			const std::vector<size_t> vStarts = FindArguments(vTokens, lBracket);
			if(vStarts.empty())
			{
				asError = "missing bracket after '" + sText + "'";
				return false;
			}
			std::vector<bool> vIsSampler(vStarts.size()-1, false);
			for(size_t lArg=0; lArg+1<vStarts.size(); ++lArg)
			{
				for(size_t j=vStarts[lArg]; j<vStarts[lArg+1]; ++j)
				{
					eShaderSamplerNVRHI type;
					if(vTokens[j].mType != eToken_Identifier || !GetSamplerType(vTokens[j].msText, type)) continue;
					const size_t lName = NextToken(vTokens, j);
					const std::string sName = vTokens[lName].msText;
					auto known = mapSamplers.insert(std::make_pair(sName, type));
					if(known.first->second != type)
					{
						asError = "the sampler '" + sName + "' has two types";
						return false;
					}
					vTokens[j] = {eToken_Done, gvSamplerTypes[type].mpTexture};
					vTokens[lName] = {eToken_Done, "hplT_" + sName + ", " + gvSamplerTypes[type].mpSampler + " hplS_" + sName};
					vIsSampler[lArg] = true;
					break;
				}
			}
			for(bool bIsSampler : vIsSampler) if(bIsSampler) mapFunctions[sText] = vIsSampler;
			// The definition itself is not a call.
			if(mapFunctions.count(sText)) vTokens[i].mType = eToken_Done;
			i = vStarts.back()-1;
			lLast = i;
		}

		////////////////////////////////
		// Leave out everything that is not used
		std::set<std::string> setUsed;
		for(const cToken &token : vTokens) if(token.mType == eToken_Identifier) setUsed.insert(token.msText);

		std::string sDeclarations, sUniforms;
		for(const cVariable &uniform : vUniforms)
		{
			if(setUsed.count(uniform.msName) == 0) continue;

			eShaderSamplerNVRHI samplerType;
			if(GetSamplerType(uniform.msType, samplerType))
			{
				auto known = mapSamplers.insert(std::make_pair(uniform.msName, samplerType));
				if(known.first->second != samplerType)
				{
					asError = "the sampler '" + uniform.msName + "' has two types";
					return false;
				}
				const int lSlot = (int)aResult.mvSamplers.size();
				if(abVertex || lSlot >= klMaxShaderSamplers || uniform.mlArraySize)
				{
					asError = "the sampler '" + uniform.msName + "' is not supported";
					return false;
				}
				aResult.mvSamplers.push_back({uniform.msName, samplerType, lSlot});
				const cSamplerType &type = gvSamplerTypes[samplerType];
				sDeclarations += "layout(set = 0, binding = " + std::to_string(lSlot) + ") uniform " + type.mpTexture + " hplT_" + uniform.msName + ";\n";
				sDeclarations += "layout(set = 0, binding = " + std::to_string(128 + lSlot) + ") uniform " + type.mpSampler + " hplS_" + uniform.msName + ";\n";
				continue;
			}

			cUniformType type;
			if(!GetUniformType(uniform.msType, type))
			{
				asError = "the type '" + uniform.msType + "' of '" + uniform.msName + "' is not supported";
				return false;
			}
			const int lAlignment = uniform.mlArraySize ? 16 : type.mlAlignment;
			const int lOffset = (aResult.mlUniformSize + lAlignment-1) / lAlignment * lAlignment;
			const int lSize = uniform.mlArraySize ? (type.mlSize+15)/16*16 * uniform.mlArraySize : type.mlSize;
			aResult.mvUniforms.push_back({uniform.msName, lOffset, type.mlComponents, uniform.mlArraySize, type.mbInteger});
			aResult.mlUniformSize = lOffset + lSize;
			sUniforms += "\tlayout(offset = " + std::to_string(lOffset) + ") " + uniform.msType + " " + uniform.msName;
			if(uniform.mlArraySize) sUniforms += "[" + std::to_string(uniform.mlArraySize) + "]";
			sUniforms += ";\n";
		}
		if(!sUniforms.empty())
		{
			sDeclarations += std::string("layout(std140, set = 0, binding = ") + (abVertex ? "256" : "257") +
								") uniform hplUniforms\n{\n" + sUniforms + "};\n";
		}

		for(const cVariable &varying : vVaryings)
		{
			if(setUsed.count(varying.msName) == 0) continue;
			if(varying.mlArraySize)
			{
				asError = "the array '" + varying.msName + "' can not be passed between the stages";
				return false;
			}
			sDeclarations += "layout(location = " + std::to_string(GetVaryingLocation(varying.msName)) + ") " +
								(abVertex ? "out " : "in ") + varying.msType + " " + varying.msName + ";\n";
		}

		std::string sFinish = "\thplFinish();\n";
		if(!abVertex)
		{
			if(setUsed.count("gl_Color"))		sDeclarations += "layout(location = 0) in vec4 hplFrontColor;\n";
			if(setUsed.count("gl_TexCoord"))	sDeclarations += "layout(location = 1) in vec4 hplTexCoord[3];\n";

			if(setUsed.count("gl_FragData"))
			{
				std::set<int> setTargets;
				for(size_t i=0; i<vTokens.size(); ++i)
				{
					if(vTokens[i].msText != "gl_FragData") continue;
					const size_t lIndex = NextToken(vTokens, NextToken(vTokens, i));
					if(lIndex < vTokens.size()) setTargets.insert(atoi(vTokens[lIndex].msText.c_str()));
				}
				sDeclarations += "vec4 hplFragData[4] = vec4[4](vec4(0.0), vec4(0.0), vec4(0.0), vec4(0.0));\n";
				sFinish = "\tif(hplAlphaTest) hplTestAlpha(hplFragData[0].a);\n";
				for(int lTarget : setTargets)
				{
					const std::string sTarget = std::to_string(lTarget);
					aResult.mlTargets |= 1u << lTarget;
					sDeclarations += "layout(location = " + sTarget + ") out vec4 hplOutColor" + sTarget + ";\n";
					sFinish += "\thplOutColor" + sTarget + " = hplFragData[" + sTarget + "];\n";
				}
			}
			else
			{
				aResult.mlTargets = 1;
				sDeclarations += "vec4 hplFragColor = vec4(0.0);\nlayout(location = 0) out vec4 hplOutColor0;\n";
				sFinish = "\tif(hplAlphaTest) hplTestAlpha(hplFragColor.a);\n\thplOutColor0 = hplFragColor;\n";
			}
		}

		////////////////////////////////
		// Replace the names in the code
		std::string sCode;
		lLast = vTokens.size();
		for(size_t i=0; i<vTokens.size(); ++i)
		{
			cToken &token = vTokens[i];
			if(token.mType == eToken_Identifier && !TokenIs(vTokens, lLast, "."))
			{
				auto function = mapFunctions.find(token.msText);
				auto sampler = mapSamplers.find(token.msText);
				if(function != mapFunctions.end())
				{
					const size_t lBracket = NextToken(vTokens, i);
					const std::vector<size_t> vStarts = TokenIs(vTokens, lBracket, "(") ? FindArguments(vTokens, lBracket) : std::vector<size_t>();
					for(size_t lArg=0; lArg+1<vStarts.size() && lArg<function->second.size(); ++lArg)
					{
						if(!function->second[lArg]) continue;
						const size_t lName = NextToken(vTokens, vStarts[lArg]-1);
						if(mapSamplers.count(vTokens[lName].msText) == 0)
						{
							asError = "'" + vTokens[lName].msText + "' is not a sampler";
							return false;
						}
						vTokens[lName] = {eToken_Done, "hplT_" + vTokens[lName].msText + ", hplS_" + vTokens[lName].msText};
					}
				}
				else if(sampler != mapSamplers.end())
				{
					token.msText = std::string(gvSamplerTypes[sampler->second].mpCombined) + "(hplT_" + sampler->first + ", hplS_" + sampler->first + ")";
				}
				else if(const char *pReplacement = GetReplacement(token.msText, abVertex))
				{
					token.msText = pReplacement;
				}
			}
			if(token.mType != eToken_Space) lLast = i;
			sCode += token.msText;
		}

		aResult.msSource = std::string("#version 450\n") + (abVertex ? gpVertexHeader : gpFragmentHeader) + sDeclarations + sCode +
							"\nvoid main()\n{\n\thplMain();\n" + sFinish + "}\n";
		return true;
	}

	//-----------------------------------------------------------------------

	bool CompileShaderNVRHI(const std::string &asSource, bool abVertex, std::vector<uint32_t> &avCode, std::string &asError)
	{
		static const bool bInitialized = glslang::InitializeProcess();
		if(!bInitialized)
		{
			asError = "glslang could not be initialized";
			return false;
		}

		const EShLanguage stage = abVertex ? EShLangVertex : EShLangFragment;
		const EShMessages messages = (EShMessages)(EShMsgSpvRules | EShMsgVulkanRules);
		const char *pSource = asSource.c_str();

		glslang::TShader shader(stage);
		shader.setStrings(&pSource, 1);
		shader.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100);
		shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3);
		shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_6);
		if(!shader.parse(GetDefaultResources(), 450, false, messages))
		{
			asError = shader.getInfoLog();
			return false;
		}

		glslang::TProgram program;
		program.addShader(&shader);
		if(!program.link(messages))
		{
			asError = program.getInfoLog();
			return false;
		}

		avCode.clear();
		glslang::GlslangToSpv(*program.getIntermediate(stage), avCode);
		if(avCode.empty()) asError = "glslang made no code";
		return !avCode.empty();
	}

	//-----------------------------------------------------------------------

}
