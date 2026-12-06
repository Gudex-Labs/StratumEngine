<div align="center">

# Stratum Engine

**An independent, modular C++20 game engine by Gudex Labs.**

[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C)
![OpenGL 4.5 Core](https://img.shields.io/badge/OpenGL-4.5%20Core-5586A4)
![Platform: Windows x64](https://img.shields.io/badge/platform-Windows%20x64-0078D4)

[Quick start](#quick-start) · [Architecture](#architecture) · [Tests](#tests) · [Third-party licenses](THIRD_PARTY_NOTICES.md) · [Documentation](#documentation)

</div>

![Stratum Editor with an editable Brush Workshop wall, Outliner, Geometry Editing and native asset thumbnails](docs/media/brush-workshop.jpg)

## Overview

Stratum Engine is a Windows x64 game engine built around a small Core and versioned native modules. Use Stratum Editor to build levels with editable brushes, place objects, and author native MaterialX materials. You can preview materials in OpenGL or Vulkan and apply them to objects or individual brush faces.

The [MaterialX Editor guide](docs/MATERIAL_TEXTURES.md) shows how to create a material, connect texture maps, and light a project with an HDRI. The [material system roadmap](docs/MATERIAL_SYSTEM_PROGRESS.md) tracks support for rendering and authoring features. **Help → About Stratum** lists the third-party libraries and their licenses.

## Quick start

Requires Windows 10/11 x64, Visual Studio 2022 or Build Tools with Desktop development with C++ (v143 and Windows SDK), CMake 3.28+, PowerShell, Node.js 22.13+ with npm, and a GPU driver supporting OpenGL 4.5 Core. See [third-party dependencies](docs/THIRD_PARTY_DEPENDENCIES.md) for the native shader and image libraries.

```powershell
git clone https://github.com/Gudex-Labs/StratumEngine.git
cd StratumEngine
.\scripts\bootstrap.ps1
cmake --preset windows-msvc
cmake --build --preset windows-release
cd UI/Electron
npm ci
npm run build
npm start
```

Open `examples/BrushWorkshop/BrushWorkshop.stratum` from **Browse** or create a new blank project. Use **Editing Mode → Geometry Editing** to create brushes and work with their faces, edges and vertices.

| Key | Action |
| --- | --- |
| `Q` / `W` / `E` / `R` | Select / Translate / Rotate / Scale |
| Right mouse + mouse / WASD | Look / navigate |
| `F` | Focus the selected entity |
| `Ctrl+S` | Save the active level |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
### Headless runtime

```powershell
.\scripts\bootstrap.ps1 -Headless
cmake --preset windows-headless
cmake --build out/windows-headless --config Release
.\out\windows-headless\bin\Release\StratumRuntime.exe --headless --ticks 120
```

## Architecture

| Component | Responsibility |
| --- | --- |
| [Core](core/) | Module lifecycle, versioned C ABI, services, events, logging, and fixed ticks |
| [Math](modules/Math/) | Independent static library for geometry, transforms, projections, and SSE2 batch operations |
| [PlatformSDL](modules/PlatformSDL/) | SDL window, input, OpenGL context, and presentation |
| [Renderer](modules/Renderer/) | GPU resources, GLSL shaders, forward lighting, and sRGB color with an offscreen depth target |
| [RenderDemo](modules/RenderDemo/) | Native viewport, World draw adapter, previews, and benchmark workloads |
| [World](modules/World/) | Levels, entities, metadata, hierarchies and editing history |
| [Assets](modules/Assets/) | Project-scoped registry and asset operations |
| [Brush](modules/Brush/) | Procedural solids, editable geometry, tessellation and Boolean operations |
| [Tools](tools/) | Manifest inspection, math benchmarks, and RenderLab GPU tests and benchmarks |

Editor modules load in dependency order through manifests. The headless runtime builds without SDL and runs independently of the graphics stack.

## Tests

```powershell
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
ctest --preset windows-release --output-on-failure
ctest --test-dir out/windows-headless -C Release --output-on-failure
```

To run the GPU suite on a Windows desktop with OpenGL 4.5 Core:

```powershell
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
cmake --build --preset windows-release
ctest --preset windows-release -L gpu --output-on-failure
.\out\windows-msvc\bin\Release\StratumRenderLab.exe --bench --width 1920 --height 1080 --out out/bench-base-1080
```

## Documentation

- [Engine architecture](docs/ARCHITECTURE.md) and [module SDK](docs/MODULE_SDK.md)
- [Math API](docs/MATH_API.md) and [coordinate conventions](docs/MATH_CONVENTIONS.md)
- [Renderer architecture](docs/RENDERER_ARCHITECTURE.md), [SDK](docs/RENDERER_SDK.md), and [rendering conventions](docs/RENDER_CONVENTIONS.md)
- [Editor and geometry milestones](docs/STAGES_06_10_QA.md) and [Brush Workshop](docs/STAGE_10.md)
- [Dependencies](docs/DEPENDENCIES.md) and [changelog](CHANGELOG.md)

## License

Stratum Engine is licensed under the [MIT License](LICENSE). Copyright © 2026 Климов Владислав Евгеньевич (Gudex). Third-party components retain their own licenses. [Third-party notices](THIRD_PARTY_NOTICES.md)
