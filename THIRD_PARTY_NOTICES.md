# Third-party notices

## Desktop application and build tools

| Component | License | What it does |
| --- | --- | --- |
| [Electron 45.6.0](https://github.com/electron/electron/blob/v45.6.0/LICENSE) | MIT | Runs the desktop editor. Its distribution includes `LICENSES.chromium.html` with notices for bundled components |
| [Chromium](https://chromium.googlesource.com/chromium/src/+/main/LICENSE) | BSD-3-Clause and individual component licenses | Renders the editor workspace |
| [Node.js](https://github.com/nodejs/node/blob/main/LICENSE) | MIT and individual component licenses | Runs the desktop process and project integration |
| [React, React DOM and Scheduler](https://github.com/react/react/blob/v19.2.6/LICENSE) | MIT | Editor panels, controls and tools |
| [Vite and its React plugin](UI/Electron/package-lock.json) | MIT | Builds and serves the editor UI |
| [TypeScript](https://github.com/microsoft/TypeScript/blob/v5.9.3/LICENSE.txt) | Apache-2.0 | Checks and compiles the editor's TypeScript source |

The [editor lockfile](UI/Electron/package-lock.json) lists the exact versions and licenses of the npm dependencies, including platform-specific and development packages. In the editor, open **Help → About Stratum** to see the component list.

## Native engine and graphics

- Dear ImGui 1.91.9b-docking. Copyright (c) 2014–2025 Omar Cornut. [MIT](third_party/licenses/DearImGui.txt). Includes upstream stb notices in the pinned source. Editor only; [commit and blob pins](cmake/imgui.lock.json).

- SDL 3.4.20. Copyright (C) 1997–2026 Sam Lantinga. [Zlib](third_party/licenses/SDL3.txt).
- yuv2rgb as included in SDL 3.4.20. Copyright (c) 2016 Adrien Descamps. [BSD-3-Clause](third_party/licenses/SDL3-yuv2rgb.txt).
- JSON for Modern C++ 3.12.0. Copyright (c) 2013–2025 Niels Lohmann and contributors. [MIT](third_party/licenses/nlohmann-json.txt).
- Khronos OpenGL Registry `glcorearb.h`. Copyright 2013–2026 The Khronos Group Inc. [MIT](third_party/licenses/Khronos-GL.txt).
- Khronos EGL Registry `khrplatform.h`. Copyright (c) 2008–2018 The Khronos Group Inc. [Khronos permissive notice](third_party/licenses/Khronos-Platform.txt).

- MaterialX v1.39.4. Copyright Contributors to the MaterialX Project. [Apache-2.0](third_party/licenses/MaterialX.txt), [upstream third-party notices](third_party/licenses/MaterialX-THIRD-PARTY.md). The selected native modules include MaterialX's vendored pugixml 1.9, copyright (c) 2006–2018 Arseny Kapoulkine. [MIT and upstream modifications](third_party/licenses/MaterialX-pugixml.txt).

- DirectXTex may2026. Copyright (c) Microsoft Corporation. [MIT](third_party/licenses/DirectXTex.txt). CPU image processing in the editor.

- Vulkan Headers and Vulkan Loader. [Apache-2.0](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/LICENSE.txt). Keep the notices supplied with the installed Vulkan SDK.
- Shaderc, glslang, SPIRV-Tools and SPIRV-Headers. Shaderc and SPIRV-Tools use Apache-2.0. SPIRV-Headers uses MIT. glslang includes BSD-3-Clause and other notices. [Shaderc](https://github.com/google/shaderc/blob/main/LICENSE) · [glslang](https://github.com/KhronosGroup/glslang/blob/main/LICENSE.txt) · [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools/blob/main/LICENSE) · [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers/blob/main/LICENSE).

- SPIRV-Reflect (from the installed Vulkan SDK). [Apache-2.0](third_party/licenses/SPIRV-Reflect.txt). [Upstream source and notices](https://github.com/KhronosGroup/SPIRV-Reflect). SDK source files retain their original copyright and license headers; preserve the notices from the installed SDK when distributing the Vulkan bridge.

The [native component list](third_party/components.json) supplies the license information shown in the editor.

SDL, JSON, MaterialX and DirectXTex are pinned in [dependencies.lock.json](cmake/dependencies.lock.json). [Khronos pins and hashes](third_party/khronos/README.md) are verified by the Renderer build. Build options are set in [Dependencies.cmake](cmake/Dependencies.cmake). Upstream files retain their original bytes.
