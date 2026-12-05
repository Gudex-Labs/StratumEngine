# Stage 11 — HWND outline QA hardening (Hotfix 01)

Windows report: Release and Headless CTest, Node tests, typecheck, Vite build and native-assets through native-source-gallery PASS. The OpenGL native-hwnd screenshot assertion failed with baseline=[0,0], selected=[0,0]. Subsequent Vulkan HWND QA was not reached. This does not prove a material regression or a false positive: the screenshots and diagnostic JSON from the failed run were not supplied.

Changes are restricted to the shared OpenGL/Vulkan HWND QA harness. It places the disposable test window above ordinary desktop windows, queries actual projected World outlines for both cubes using the last presented camera and render extent, maps those edges into the real desktop capture, counts the same orange color criterion within independent contour masks and retains the original >12 additional pixels requirement for each object. Both objects must have valid geometry in separate halves; a missing contour, blank/unchanged capture or unrelated orange pixels cannot pass. Capture crop, display and window bounds must stay consistent. Reports retain baseline/selected screenshots, projected geometry, camera and overlay-triangle metrics. No application behavior, render pipeline, core, materials, or build script changes.

Verification: 78/78 Node.js tests passed locally on the supplied Stage 10.1 archive with Hotfix 04, acceptance docs, Stage 11 and this patch applied. Includes two new synthetic raster tests. Windows/Electron and physical GPU were not available; the real screenshot test remains unverified.

Install in project root, close editor and run the existing script:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless
```

Keep the desktop unlocked and leave the QA window unobstructed while capturing. If it still fails, provide hwnd-result.json, hwnd-result-outline-baseline.png, hwnd-result-outline-selected-10.png (or the last emitted capture) and native-hwnd.log from the latest run. Do not disable the assertion, skip Vulkan QA or infer a graphics fix from the portable tests. Stage 11 remains unapproved.
