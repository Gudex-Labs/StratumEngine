# Stage 11 — Hotfix 03: isolate regression fixture

The supplied Windows summary shows 4 failures (`vulkan.provider_scene`, `vulkan.editor_integration`, `vulkan.shared_world`, `world.preview_gallery`), but does not include the failing assertions. All four tests share the editable SourceLightingGallery example and assert an inventory of exactly 53 entities. The cause on Windows has not yet been established.

On the last supplied full source archive plus Stage 10.1.15 Hotfix 04 and Stage 11 patches through Hotfix 02, all four tests pass with a portable C++20 build using the original scene. Removing just one leaf entity in a disposable copy reproduces failures in all four. The new fixture is a byte-for-byte copy of the original scene and manifest, isolated from editable samples and user projects. CTest GPU Gallery tests and native-source-gallery now use the same fixture as CPU tests. All original assertions remain. No production code or build script is changed.

Apply the archive in the engine root. Reconfigure using the existing Build-And-Run.ps1 as usual:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless
```

For a short check against existing compiled executables before a full build:

```powershell
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON -DBUILD_TESTING=ON -DSTRATUM_VULKAN_PREVIEW=ON
ctest --preset windows-release -R '^(vulkan[.](provider_scene|editor_integration|shared_world)|world[.]preview_gallery)$' --output-on-failure -V
```

If a test still fails, retain the full output including the first failing assertion; this patch does not diagnose unrelated Windows compiler/ABI/GPU problems. Do not remove CTest assertions or overwrite the user's example scene.

Local checks: 4/4 affected CPU tests pass on isolated fixture; 4/4 fail when run against deliberately edited copy; 78/78 Node tests pass. No Windows MSVC, real HWND, or GPU run performed here.
