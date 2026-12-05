# Third-party notices

- Dear ImGui 1.91.9b-docking. Copyright (c) 2014–2025 Omar Cornut. [MIT](third_party/licenses/DearImGui.txt). Includes upstream stb notices in the pinned source. Editor only; [commit and blob pins](cmake/imgui.lock.json).

- SDL 3.4.20. Copyright (C) 1997–2026 Sam Lantinga. [Zlib](third_party/licenses/SDL3.txt).
- yuv2rgb as included in SDL 3.4.20. Copyright (c) 2016 Adrien Descamps. [BSD-3-Clause](third_party/licenses/SDL3-yuv2rgb.txt).
- JSON for Modern C++ 3.12.0. Copyright (c) 2013–2025 Niels Lohmann and contributors. [MIT](third_party/licenses/nlohmann-json.txt).
- Khronos OpenGL Registry `glcorearb.h`. Copyright 2013–2026 The Khronos Group Inc. [MIT](third_party/licenses/Khronos-GL.txt).
- Khronos EGL Registry `khrplatform.h`. Copyright (c) 2008–2018 The Khronos Group Inc. [Khronos permissive notice](third_party/licenses/Khronos-Platform.txt).

- MaterialX v1.39.4. Copyright Contributors to the MaterialX Project. [Apache-2.0](third_party/licenses/MaterialX.txt), [upstream third-party notices](third_party/licenses/MaterialX-THIRD-PARTY.md). The selected native modules include MaterialX's vendored pugixml 1.9, copyright (c) 2006–2018 Arseny Kapoulkine. [MIT and upstream modifications](third_party/licenses/MaterialX-pugixml.txt).

- DirectXTex may2026. Copyright (c) Microsoft Corporation. [MIT](third_party/licenses/DirectXTex.txt). CPU image processing in the editor.

SDL, JSON, MaterialX and DirectXTex are pinned in [dependencies.lock.json](cmake/dependencies.lock.json). [Khronos pins and hashes](third_party/khronos/README.md) are verified by the Renderer build. Build options are set in [Dependencies.cmake](cmake/Dependencies.cmake). Upstream files retain their original bytes.
