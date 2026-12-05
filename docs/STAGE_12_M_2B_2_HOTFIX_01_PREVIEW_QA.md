# Stage 12.M.2b.2 Hotfix 01 — Neutral Material Preview QA

## Windows report

The first M.2b.2 Windows run successfully compiled MSVC OpenGL and Vulkan bridges, passed 77 Release CTests, 53 Headless CTests, 3 Vulkan GPU preview/gallery/editor tests, 94 Node tests, TypeScript, Vite, native-assets (including actual OpenGL material previews), native-levels, native-brush, native-source-gallery and native-hwnd. The new Vulkan material QA stopped at `native-hwnd.cjs:386`, `Expected lit object at preview center`. No failing BMP or RGB value was supplied.

## Defective assertion

The old test defined a visible white cube as `max(center RGB)-min(center RGB)>3`. This measures channel variation (chroma), not brightness or geometry. For the actual default camera yaw -130 degrees, pitch 32 degrees and light yaw -140 degrees, the central ray hits the cube's -Y face. The existing preview fragment shader uses ambient `(0.24, 0.26, 0.285)` at a vertical face and adds daylight `(1, .91, .79)*.82*dot(N,L)`. With dot(N,L) approximately .292, the diffuse+ambient linear RGB is approximately (.4795,.4779,.4742), or sRGB (184,184,183) before the negligible specular term. The expected clear background .03 linear is sRGB 48. Thus the original criterion rejects a valid, brightly lit neutral object. The exact pixels of the failed Windows run are unknown; a rendering issue is not ruled out until the revised test executes on Windows.

## Correction

* Compare actual BMP pixels against the expected sRGB clear color, using a threshold of 12 levels to measure foreground coverage and 3 levels for clear pixels.
* Every rendered frame must have at least 1% foreground and 1% clear pixels. The default white cube must cover 5–85% of the image, leave all four sampled corners clear and have at least 73 of 81 center samples with all three channels at least 40 levels above clear. Center RGB uses per-channel medians of a 9x9 region, rather than one pixel.
* Preserve all existing checks for two distinct imported textures, cyan, red/blue channel order, geometry, orbit, zoom, pan, lighting, background, missing texture, rejection of invalid camera, resource recreation, World serialization and zero readback in the main viewport.
* Save each actual Vulkan preview BMP next to the existing QA result JSON and log its center RGB, expected clear and foreground percentage. Include per-frame metrics in the QA JSON, including in the failure path. The files are confined to the existing QA run directory.
* Add three Node regression tests for the neutral-color case, blank/wrong-clear/tiny/dark/off-center frames, BGR decoding and changed sRGB clear. These use synthetic fixtures and do not execute Vulkan.

## Scope and validation

Only QA files and this document change. No renderer, shader, ABI, UI, material data, dependency or build-script changes. `npm test`: 97/97 PASS. `node --check tests/native-hwnd.cjs`: PASS. Actual GPU execution is still required; the corrected test is not evidence that the physical Vulkan material preview has passed. Install over M.2b.2 and use the existing `Build-And-Run.ps1 -VulkanPreview -Headless`. Expected counts: 97 Node, 77 Release, 53 Headless. On failure provide `native-hwnd-vulkan.log`, the existing Vulkan HWND result JSON and the associated `*-material-*.bmp` files from that QA run.
