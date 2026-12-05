# Stage 12.1 — Brush Surface & UV Editing

Stage 11 Hotfix 03 was accepted by the author (8/10, all 34 manual and automated acceptance entries PASS). Baseline: StratumEngine(2).zip + accepted Hotfix 04, acceptance documentation, Stage 11 and Hotfixes 01–03. The existing Build-And-Run.ps1, input lifecycle, viewport drag-and-drop, mesh material workflow, user projects, shaders, Core and graphics API contracts are unchanged.

Stage 12 (Surface & Texture Editing) is split for QA: 12.1 source Brush faces and planar UV controls; 12.2 external texture import and rendering. 12.1 does not complete Stage 12. Texture files are not imported or rendered by this patch.

## Workflow

1. Open a disposable project and create a Box Brush via Geometry Editing, or select an existing Brush (not a Mesh Renderer primitive).
2. In Geometry Editing switch to Face mode. Click a source face or set its index. A Surface section appears in the existing panel.
3. Choose a material asset in the dropdown (copies its preset and tint), or choose a built-in preset and tint. Set UV Repeat U/V, Offset U/V and Rotation in degrees. Click Apply Surface. The change is an ordinary World history transaction; Undo/Redo works. Changes are shown after Apply, not while dragging controls.
4. Choose a different face and use a different material. Reset Face restores the original gray surface; Reset All Surfaces clears overrides on this Brush. Reset before changing source topology (shape, source dimensions, segments or geometry edits). Ordinary object transforms and CSG operations remain available. This explicit restriction prevents face indices from silently moving to unrelated geometry.
5. Save/reopen the level, then verify on OpenGL and Vulkan. No change to old levels unless the user actually paints a surface.

## Data & architecture

Optional `brush.surfaces` array in the existing scene schema v1:

```json
[{"face":1,"surface":{"preset":"brick","tint":[1,1,1],"repeat":[2,3],"offset":[0.25,0.5],"rotation":90}}]
```

Index references a face of the *generated source Brush* before placement and world CSG. Polygon provenance follows source-face and owner through transforms and BSP splits. Coplanar surfaces removed by CSG do not render. New cut faces retain provenance of the cutting Brush. The planar mapping is world-space (100 cm per repeat at multiplier 1), not texture-lock/local UV. UV is transformed as `rotate(baseUV * repeat) + offset`, about the planar origin. Limits: repeat 0.01–100; offset −100–100; rotation −360–360 degrees; RGB 0–1. Maximum 128 overrides per Brush, 128 distinct surface material batches per active scene; existing vertex and CSG budgets retained. Malformed or duplicate face indices, invalid values, and out-of-budget edits are rejected transactionally. Presets remain original six opaque preview surfaces. Assets are copied by value, not referenced live. Direct material drag/drop onto a Brush face and texture locking are not included in 12.1. Existing Mesh drag-and-drop is unchanged.

The new `stratum.world.brush_surface` v1 service is independent of the existing World and Brush v1 ABI. The old merged brush mesh remains available for geometry/legacy clients. Scenes without surface overrides retain the prior draw path. RenderDemo uploads material batches only on changed mesh serial and uses the standard UV-sampling path; Vulkan uses the same RenderDemo submission through its provider. No shader modifications. All surfaces still use the actual CSG mesh rather than overlay decals. No Core changes.

## Build and acceptance

Extract at repository root with replacement. Use the one existing build script:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless
```

No additional script and no cleanup of `out`. A native incremental rebuild is necessary. Expected Release CTest count: 76 (new `world.brush_surface`); Node.js count: 79. Counts on Windows are not yet verified. Existing native-brush test is extended to verify pixel changes after assigning a face, modifying UVs, undo/redo and round-trip. Existing Vulkan shared-world test now exercises the new native surface service and UV submission.

Local actual results: Node 79/79; portable C++20 World tests 13/13 (including the unchanged gallery); Brush tests 4/4; Vulkan provider, editor integration and shared-world tests 3/3 (CPU submission, not GPU execution); TSX transpilation and JS syntax checks pass. Windows MSVC, full CTest/GPU suite, production build, full TS typecheck, live OpenGL/Vulkan screenshots and interaction remain unverified in this environment. Approve 12.1 only after checking the editor on Windows. Next: 12.2 external texture import and native rendering. Stage 13 must wait until all Stage 12 work is accepted.
