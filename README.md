<h1 align="center">Amnesia: The Dark Descent NVRHI</h1>

<p align="center">
  <strong>64-bit port of <em>Amnesia: The Dark Descent</em> (HPL2) with an optional Vulkan renderer</strong>
</p>

<p align="center">
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/License-GPLv3-blue.svg" alt="License: GPLv3" />
  </a>
  <img src="https://img.shields.io/badge/Platform-Windows%20x64-2ea44f" alt="Platform: Windows x64" />
  <img src="https://img.shields.io/badge/State-Early-orange" alt="State: early" />
</p>

The engine and game code of *Amnesia: The Dark Descent* for 64-bit Windows. You need your own copy of the game to play.

This is a fork of [NakedAmnesiaTheDarkDescent](https://github.com/atsb/NakedAmnesiaTheDarkDescent) by atsb, which serves as its base. The fork adds a second renderer for Vulkan, built on [NVRHI](https://github.com/NVIDIA-RTX/NVRHI), the rendering interface from NVIDIA. It draws the same picture as the OpenGL renderer, which is still the default. Ray tracing and DLSS are planned and **not in the code yet**.

## State

| Part | State |
|---|---|
| Game, Windows x64 | Builds with Visual Studio 2022, see [Building](#building) |
| OpenGL renderer | The default |
| Vulkan renderer (NVRHI) | Works in the tested levels, see [Vulkan](#vulkan) |
| Ray tracing and DLSS | Planned |
| Launcher | Builds. It starts `AmnesiaTDD.bin.x86_64.exe` from the same folder |
| Level, model, material and particle editors, map and model viewer | Build |
| Linux and macOS | Not supported. The CMake files are from the original release and need folders and libraries that are not in the repository, for example `HPL2/dependencies/OALWrapper` |

- **Tested:** the `Release` and `Debug` builds of all these programs for x64. The `Release` game runs with the data of the Steam version on Windows with a GeForce RTX 2080 Ti: the main menu, and loading, saving, loading a save and closing in three levels.
- **Tested with Vulkan:** on the same system, fixed views of all 33 levels in `maps/main` look the same as with OpenGL, with shadows, fog and post effects. The Vulkan validation layer reports nothing there. The main menu and three levels also run in the game, and saving and loading a save work in one of them.
- **Launcher:** opening and closing it and choosing the renderer are tested. The other settings and starting the game from it are not.
- **Untested:** other graphics cards, a longer playthrough, how the sound is, and running the editors and the viewers.

## Running the game

This repository has no textures, models, levels, sounds or shaders of the game. You need a legitimate copy.

1. Make a copy of your game folder, so that the original stays as it is. The 64-bit libraries can have the same names as the ones of the game.
2. Copy `AmnesiaTDD.bin.x86_64.exe` from `x64/Release` into the copy, next to the folder `config`.
3. Copy all `.dll` files from `HPL2/dependencies/lib/Win64` to the same place.
4. Copy `OpenAL32.dll` from `x64/Release` to the same place. The build makes it from the included [OpenAL Soft](https://openal-soft.org/).
5. Start `AmnesiaTDD.bin.x86_64.exe`.

If Windows misses `VCRUNTIME140.dll` or `MSVCP140.dll`, install the [Visual C++ Redistributable](https://aka.ms/vc14/vc_redist.x64.exe).

## Settings

The game keeps its settings, saves and log in a folder below `Amnesia/` in your documents folder. The entry `MainSaveFolder` in `config/main_init.cfg` of the game sets its name. If the original game uses the same folder, make a backup of your saves first.

| File | Description |
|---|---|
| `main_settings.cfg` | Main settings, for example graphics and sound |
| `user_settings.cfg` | Settings of a profile, in the folder of the profile |
| `hpl.log` | Log of the game |

The log can say that a file `does not have right MAP_CACHE version`. This is harmless. The base project uses its own version number for these files, so the game loads the map without the cache of the original game.

### Vulkan

Choose *Vulkan* as the renderer in the graphic options of the launcher, or set `RenderBackend="Vulkan"` in the `Graphics` section of `main_settings.cfg`. The entry is there after the first start. The graphics card and its driver need Vulkan 1.3. If they do not have it, the game uses OpenGL and writes the reason to `hpl.log`.

Two environment variables help with tests:

| Variable | Description |
|---|---|
| `AMNESIA_RENDER_BACKEND` | `OpenGL` or `Vulkan`, used instead of the setting |
| `AMNESIA_VULKAN_VALIDATION` | `1` turns on the Vulkan validation layer, if it is installed. Its messages are in `hpl.log` |

## Building

You need Git and Visual Studio 2022 or its Build Tools with *Desktop development with C++* (toolset v143), *C++ CMake tools for Windows* and a Windows SDK. CMake is only used for OpenAL Soft and the Vulkan renderer, the solution starts it by itself. The Vulkan SDK is not needed.

Run this in the *Developer PowerShell for VS 2022*:

```powershell
git clone https://github.com/mogeldev/AmnesiaTheDarkDescentNVRHI.git
cd AmnesiaTheDarkDescentNVRHI
msbuild Amnesia.sln /p:Configuration=Release /p:Platform=x64 /m
```

The game is `x64/Release/AmnesiaTDD.bin.x86_64.exe`, and the editors and viewers are next to it. To build only the game, add `/t:Lux`. With `Configuration=Debug`, the game is `x64/Debug/Lux.exe`.

The launcher is not in the solution. Build it after the game, with the same configuration:

```powershell
msbuild amnesia/src/launcher/Launcher.vcxproj /p:Configuration=Release /p:Platform=x64 /m
```

It is then in `amnesia/redist`.

- The FBX SDK is not needed. The FBX loader is turned off in the code.
- The solution also has x86 configurations, but the repository only has the prebuilt libraries for x64.

### Comparing the renderers

`RenderTest` draws fixed views of levels with one of the renderers and compares the pictures. The solution does not build it by itself:

```powershell
msbuild HPL2/tools/rendertest/RenderTest.vcxproj /p:Configuration=Release /p:Platform=x64 "/p:SolutionDir=$PWD\" /m
```

Copy `x64/Release/RenderTest.exe` next to the game and run it there:

```powershell
.\RenderTest.exe opengl out/gl maps/main/ch02/18_cistern.map
.\RenderTest.exe vulkan out/vk maps/main/ch02/18_cistern.map
.\RenderTest.exe compare out/gl out/vk
```

### Folders

| Folder | Content |
|---|---|
| `HPL2/core` | The engine |
| `HPL2/core/sources/impl/NVRHI` | The Vulkan renderer |
| `HPL2/dependencies` | Headers, sources and x64 libraries of the dependencies |
| `HPL2/tools` | Editors, viewers and converters |
| `amnesia/src/game` | The game (project `Lux`) |
| `amnesia/src/launcher` | The launcher |

## What comes from the base project

The base project made the original source code build for 64-bit Windows, and this fork builds on that work:

- **64-bit port** with project files for Visual Studio 2022
- **No NVIDIA Cg libraries** to link. The game already used GLSL shaders
- **No FBX SDK**, which was needed before and is hard to get in the old version
- **Dependencies in the repository**, as source code or as x64 libraries

## Credits and license

- **Frictional Games** for the original game and its source code: [AmnesiaTheDarkDescent](https://github.com/FrictionalGames/AmnesiaTheDarkDescent)
- **atsb** for the project that this fork is based on
- **OpenAL Soft** 1.25.2 for sound, unchanged in `HPL2/dependencies/sources/openal-soft`, under the [LGPL](HPL2/dependencies/sources/openal-soft/COPYING) with some parts under other licenses in the same folder
- **NVRHI**, **glslang** 16.7.0 and **Vulkan-Headers** 1.4.363 for the Vulkan renderer, in `HPL2/dependencies/sources` without the parts that are not needed. Their licenses are in the same folders: [NVRHI](HPL2/dependencies/sources/nvrhi/LICENSE.txt), [glslang](HPL2/dependencies/sources/glslang/LICENSE.txt), [Vulkan-Headers](HPL2/dependencies/sources/vulkan-headers/LICENSE.md)

The code is under the [GPLv3](LICENSE), like the original release. The game assets remain the property of Frictional Games.
