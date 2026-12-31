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

// Draws the same views of levels with OpenGL or Vulkan and compares the pictures.
// Start it in the directory of the game:
//
//   RenderTest <opengl|vulkan> <output directory> <map file> [more map files]
//   RenderTest compare <directory A> <directory B>
//
// The camera, the time step and the random numbers are fixed. Draw everything twice with
// the same backend to see how much the pictures differ on their own.

#include "hpl.h"

#include <SDL2/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

using namespace hpl;

static cEngine *gpEngine = NULL;
static tVector3fVec gvStartPositions;

static const float gfTimeStep = 1.0f/60.0f;

//--------------------------------------------------------------------------------

class cTestObjectLoader : public cEntityLoader_Object
{
public:
	cTestObjectLoader() : cEntityLoader_Object("Object") {}

	void BeforeLoad(cXmlElement *apRootElem, const cMatrixf &a_mtxTransform,cWorld *apWorld, cResourceVarsObject *apInstanceVars){}
	void AfterLoad(cXmlElement *apRootElem, const cMatrixf &a_mtxTransform,cWorld *apWorld, cResourceVarsObject *apInstanceVars){}
};

class cTestStartLoader : public iAreaLoader
{
public:
	cTestStartLoader() : iAreaLoader("PlayerStart") {}

	void Load(const tString &asName, int alID, bool abActive, const cVector3f &avSize, const cMatrixf &a_mtxTransform,cWorld *apWorld)
	{
		gvStartPositions.push_back(a_mtxTransform.GetTranslation());
	}
};

//--------------------------------------------------------------------------------

static bool SavePicture(const std::string &asFile)
{
	iLowLevelGraphics *pLowGfx = gpEngine->GetGraphics()->GetLowLevel();
	pLowGfx->SetCurrentFrameBuffer(NULL);
	cBitmap *pBitmap = pLowGfx->CopyFrameBufferToBitmap();
	const int lW = pBitmap->GetWidth(), lH = pBitmap->GetHeight(), lBpp = pBitmap->GetBytesPerPixel();
	const unsigned char *pSrc = pBitmap->GetData(0,0)->mpData;

	SDL_Surface *pSurface = SDL_CreateRGBSurfaceWithFormat(0, lW, lH, 24, SDL_PIXELFORMAT_RGB24);
	for(int y=0; pSurface && y<lH; ++y)
	{
		// The first row of the bitmap is the bottom row.
		unsigned char *pDest = (unsigned char*)pSurface->pixels + (lH-1-y)*pSurface->pitch;
		for(int x=0; x<lW; ++x)
			for(int c=0; c<3; ++c) pDest[x*3 + c] = pSrc[(y*lW + x)*lBpp + c];
	}
	const bool bOk = pSurface && SDL_SaveBMP(pSurface, asFile.c_str()) == 0;
	if(!bOk) printf("FAILED to save %s\n", asFile.c_str());
	SDL_FreeSurface(pSurface);
	hplDelete(pBitmap);
	return bOk;
}

//--------------------------------------------------------------------------------

/** The same order as in cEngine::Run. The last frame is saved. */
static bool RenderFrames(const std::string &asFile, int alFrames)
{
	bool bOk = true;
	for(int i=0; i<alFrames; ++i)
	{
		cMath::Randomize(i+1);
		gpEngine->GetInput()->Update(gfTimeStep);
		gpEngine->GetUpdater()->RunMessage(eUpdateableMessage_PreUpdate, gfTimeStep);
		gpEngine->GetUpdater()->RunMessage(eUpdateableMessage_Update, gfTimeStep);
		gpEngine->GetUpdater()->RunMessage(eUpdateableMessage_PostUpdate, gfTimeStep);

		gpEngine->GetUpdater()->RunMessage(eUpdateableMessage_OnDraw, gfTimeStep);
		gpEngine->GetScene()->Render(gfTimeStep, tSceneRenderFlag_All);
		gpEngine->GetUpdater()->RunMessage(eUpdateableMessage_OnPostRender, gfTimeStep);
		if(i == alFrames-1) bOk = SavePicture(asFile);

		gpEngine->GetGraphics()->GetLowLevel()->SwapBuffers();
		gpEngine->GetUpdater()->RunMessage(eUpdateableMessage_OnPostBufferSwap);
	}
	printf("%s\n", asFile.c_str());
	fflush(stdout);
	return bOk;
}

//--------------------------------------------------------------------------------

static bool TestMap(const std::string &asMap, const std::string &asOutput, cViewport *apViewport, iPostEffect **apEffects)
{
	gvStartPositions.clear();
	gpEngine->GetResources()->AddResourceDir(cString::To16Char(cString::GetFilePath(asMap)), false);
	cMath::Randomize(1);
	cWorld *pWorld = gpEngine->GetScene()->LoadWorld(cString::GetFileName(asMap), 0);
	if(pWorld == NULL)
	{
		printf("FAILED to load %s\n", asMap.c_str());
		return false;
	}

	apViewport->SetWorld(pWorld);
	apViewport->GetRenderSettings()->mbSSAOActive = true;
	cCamera *pCamera = apViewport->GetCamera();
	pCamera->SetPosition((gvStartPositions.empty() ? cVector3f(0) : gvStartPositions[0]) + cVector3f(0,1.5f,0));
	pCamera->SetPitch(-0.1f);
	pCamera->SetYaw(0);

	const std::string sName = asOutput + "/" + cString::SetFileExt(cString::GetFileName(asMap), "");
	bool bOk = true;
	for(int i=0; i<4; ++i)
	{
		pCamera->SetYaw(kPi2f * (float)i);
		bOk = RenderFrames(sName + "_view" + std::to_string(i) + ".bmp", 30) && bOk;
	}
	pCamera->SetYaw(0);

	// A light at the camera, a bit to the side so that its shadows can be seen
	cLightSpot *pLight = pWorld->CreateLightSpot("RenderTestLight");
	pLight->SetDiffuseColor(cColor(1.0f,0.9f,0.7f,1));
	pLight->SetFOV(cMath::ToRad(70));
	pLight->SetRadius(15);
	pLight->SetCastShadows(true);
	cMatrixf mtxLight = cMath::MatrixInverse(pCamera->GetViewMatrix());
	mtxLight.SetTranslation(pCamera->GetPosition() + cVector3f(0.5f,0.3f,0));
	pLight->SetMatrix(mtxLight);
	bOk = RenderFrames(sName + "_shadow.bmp", 10) && bOk;

	const bool bFog = pWorld->GetFogActive();
	pWorld->SetFogActive(true);
	pWorld->SetFogStart(1);
	pWorld->SetFogEnd(12);
	pWorld->SetFogFalloffExp(1);
	pWorld->SetFogColor(cColor(0.3f,0.35f,0.4f,1));
	bOk = RenderFrames(sName + "_fog.bmp", 10) && bOk;
	pWorld->SetFogActive(bFog);

	const char *vEffectNames[] = { "trail", "radial", "sepia" };
	for(int i=0; i<3; ++i)
	{
		apEffects[i]->Reset();
		apEffects[i]->SetActive(true);
		RenderFrames(sName + "_" + vEffectNames[i] + ".bmp", 5);
		pCamera->SetYaw(0.05f);
		bOk = RenderFrames(sName + "_" + vEffectNames[i] + "_moved.bmp", 2) && bOk;
		pCamera->SetYaw(0);
		apEffects[i]->SetActive(false);
	}

	apViewport->GetRenderSettings()->mpRenderList->Clear();
	apViewport->SetWorld(NULL);
	gpEngine->GetScene()->DestroyWorld(pWorld);
	return bOk;
}

//--------------------------------------------------------------------------------

static int Run(const std::vector<std::string> &avArgs)
{
	const std::string sOutput = avArgs[1];
	const bool bVulkan = avArgs[0] == "vulkan";
	cPlatform::CreateFolder(cString::To16Char(sOutput));
	SetLogFile(cString::To16Char(sOutput + "/rendertest.log"));

	cRendererDeferred::SetGBufferType(eDeferredGBuffer_32Bit);
	cRendererDeferred::SetNumOfGBufferTextures(3);
	cRendererDeferred::SetSSAOLoaded(true);
	cRendererDeferred::SetSSAOType(eDeferredSSAO_OnColorBuffer);

	cMath::Randomize(1);
	cEngineInitVars vars;
	vars.mGraphics.mvScreenSize = cVector2l(1280,720);
	vars.mGraphics.msWindowCaption = "Render test";
	gpEngine = CreateHPLEngine(bVulkan ? eHplAPI_Vulkan : eHplAPI_OpenGL, eHplSetup_All, &vars);
	gpEngine->GetGraphics()->GetLowLevel()->SetVsyncActive(false);

	cResources *pResources = gpEngine->GetResources();
	pResources->LoadResourceDirsFile("resources.cfg");
	pResources->GetMaterialManager()->SetTextureFilter(eTextureFilter_Trilinear);
	gpEngine->GetPhysics()->LoadSurfaceData("materials.cfg");
	pResources->AddEntityLoader(hplNew( cTestObjectLoader, () ), true);
	pResources->AddAreaLoader(hplNew( cTestStartLoader, () ));

	cGraphics *pGraphics = gpEngine->GetGraphics();
	cCamera *pCamera = gpEngine->GetScene()->CreateCamera(eCameraMoveMode_Fly);
	pCamera->SetFOV(cMath::ToRad(70));
	pCamera->SetNearClipPlane(0.05f);
	pCamera->SetFarClipPlane(1000);
	cViewport *pViewport = gpEngine->GetScene()->CreateViewport(pCamera);
	pViewport->SetRenderer(pGraphics->GetRenderer(eRenderer_Main));

	// The same effects as in the game
	cPostEffectComposite *pComposite = pGraphics->CreatePostEffectComposite();
	pViewport->SetPostEffectComposite(pComposite);
	cPostEffectParams_Bloom bloomParams;
	cPostEffectParams_ImageTrail trailParams;
	cPostEffectParams_RadialBlur radialParams;
	cPostEffectParams_ColorConvTex sepiaParams;
	sepiaParams.msTextureFile = "colorconv_sepia.tga";
	pComposite->AddPostEffect(pGraphics->CreatePostEffect(&bloomParams), 100);
	iPostEffect *vEffects[3] = { pGraphics->CreatePostEffect(&trailParams), pGraphics->CreatePostEffect(&radialParams),
								pGraphics->CreatePostEffect(&sepiaParams) };
	const int vPrio[3] = { 10, 9, 4 };
	for(int i=0; i<3; ++i)
	{
		pComposite->AddPostEffect(vEffects[i], vPrio[i]);
		vEffects[i]->SetActive(false);
	}

	bool bOk = true;
	for(size_t i=2; i<avArgs.size(); ++i) bOk = TestMap(avArgs[i], sOutput, pViewport, vEffects) && bOk;

	DestroyHPLEngine(gpEngine);
	printf(bOk ? "done\n" : "done, with errors\n");
	return bOk ? 0 : 1;
}

//--------------------------------------------------------------------------------

static SDL_Surface* LoadPicture(const std::string &asFile)
{
	SDL_Surface *pLoaded = SDL_LoadBMP(asFile.c_str());
	if(pLoaded == NULL) return NULL;
	SDL_Surface *pSurface = SDL_ConvertSurfaceFormat(pLoaded, SDL_PIXELFORMAT_RGB24, 0);
	SDL_FreeSurface(pLoaded);
	return pSurface;
}

static int Compare(const std::string &asDirA, const std::string &asDirB)
{
	tWStringList lstFiles;
	cPlatform::FindFilesInDir(lstFiles, cString::To16Char(asDirA), _W("*.bmp"));
	lstFiles.sort();

	// Differences up to this are normal, every driver filters a bit differently.
	const int lTolerance = 6;
	int lNum = 0, lBad = 0;
	for(const tWString &sFileW : lstFiles)
	{
		const std::string sFile = cString::To8Char(sFileW);
		if(sFile.compare(0, 5, "diff_") == 0) continue;
		++lNum;

		SDL_Surface *pA = LoadPicture(asDirA + "/" + sFile), *pB = LoadPicture(asDirB + "/" + sFile);
		if(pA == NULL || pB == NULL || pA->w != pB->w || pA->h != pB->h)
		{
			printf("MISSING  %s\n", sFile.c_str());
			++lBad;
			SDL_FreeSurface(pA);
			SDL_FreeSurface(pB);
			continue;
		}

		int lMax = 0, lOver = 0;
		double fSum = 0;
		SDL_Surface *pDiff = SDL_CreateRGBSurfaceWithFormat(0, pA->w, pA->h, 24, SDL_PIXELFORMAT_RGB24);
		for(int y=0; y<pA->h; ++y)
		{
			const unsigned char *a = (unsigned char*)pA->pixels + y*pA->pitch, *b = (unsigned char*)pB->pixels + y*pB->pitch;
			unsigned char *d = (unsigned char*)pDiff->pixels + y*pDiff->pitch;
			for(int x=0; x<pA->w; ++x)
			{
				int lPixel = 0;
				for(int c=0; c<3; ++c)
				{
					const int lDiff = abs((int)a[x*3+c] - (int)b[x*3+c]);
					lPixel = std::max(lPixel, lDiff);
					fSum += lDiff;
					d[x*3+c] = (unsigned char)std::min(lDiff*8, 255);
				}
				lMax = std::max(lMax, lPixel);
				if(lPixel > lTolerance) ++lOver;
			}
		}
		const double fPercent = 100.0 * lOver / (pA->w*pA->h);
		const bool bOk = fPercent < 1.0;
		if(!bOk) ++lBad;
		printf("%s  %-45s max %3d  mean %6.3f  over %6.3f%%\n", bOk ? "ok      " : "DIFFERS ", sFile.c_str(), lMax,
				fSum / (pA->w*pA->h*3.0), fPercent);
		if(lOver) SDL_SaveBMP(pDiff, (asDirB + "/diff_" + sFile).c_str());
		SDL_FreeSurface(pDiff);
		SDL_FreeSurface(pA);
		SDL_FreeSurface(pB);
	}
	printf("%d of %d pictures differ\n", lBad, lNum);
	return lBad || lNum == 0 ? 1 : 0;
}

//--------------------------------------------------------------------------------

int hplMain(const tString &asCommandLine)
{
	std::vector<std::string> vArgs;
	std::istringstream line(asCommandLine);
	// Backslashes belong to the paths.
	for(std::string sArg; line >> std::quoted(sArg, '"', '\x01'); ) vArgs.push_back(cString::ReplaceCharTo(sArg, "\\", "/"));

	if(vArgs.size() == 3 && vArgs[0] == "compare") return Compare(vArgs[1], vArgs[2]);
	if(vArgs.size() >= 3 && (vArgs[0] == "opengl" || vArgs[0] == "vulkan")) return Run(vArgs);

	printf("Usage: RenderTest <opengl|vulkan> <output directory> <map file> [more map files]\n"
			"       RenderTest compare <directory A> <directory B>\n");
	return 2;
}
