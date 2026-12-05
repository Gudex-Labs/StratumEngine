# Stage 10.1.08.3.2 — Shader build hotfix 1

Windows build succeeded but `vulkan.gallery_hwnd` failed with identical textured/untextured pixels and vertex inputs 3/4 unused. Preview.1 and Preview.2 shared the same SPIR-V filenames; MSBuild could reuse stale outputs when extracted source timestamps were older. The new source shader consumes both attributes. This hotfix eliminates that stale-output path; actual Windows GPU verification is still required.

- Always compile both small shaders when building the optional Vulkan target, using configuration-specific output directories and provider-v2 filenames. Old preview binaries are never selected by the updated executable.
- Require Preview version `0.1.0-vulkan-preview.2-hotfix.1`; refresh only changed Vulkan native source timestamps if the installed executable differs.
- Log loaded shader filenames and sizes, and ON/OFF/restored frame hashes; retain all original GPU assertions.
- Rename local frame target to remove MSVC C4459.

Extract into the project root over Stage 10.1.08.3.2. Close editor and preview. Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File '.\Build-And-Run.ps1' -ExpectedVersion '0.1.0-editor.hwnd.8' -VulkanPreview -NoLaunch
```

Local checks: portable policy and World/RenderDemo provider tests PASS. CMake shader target tested with a mock compiler and deliberately older shader source timestamps (Release twice, Debug once): PASS. This tests build orchestration only, not SPIR-V compilation or Windows Vulkan. No changes to OpenGL or to actual shader lighting/texture formulas.
