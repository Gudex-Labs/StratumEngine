# Stage 11 — Material System (foundation)

## Baseline
Source: author's StratumEngine(2).zip plus accepted Stage 10.1.15 Hotfix 04 and Stage 10.1 acceptance docs. Stage 11 scope reconstructed with the author's authorization. No changes to Core, World schema, native rendering, graphics IPC lifecycle, previous tools, or Build-And-Run.ps1. No new build script, package or external dependency.

## Architecture
`modules/Materials` exposes a header-only C++ data contract discovered by existing CMake. The Assets module implements persistence using its existing guarded project paths and atomic metadata publication. File `.stratummaterial` (JSON UTF-8, up to 4096 bytes when reading):

```json
{"format":"StratumMaterial","version":1,"material":{"preset":"brick","tint":[0.75,0.78,0.82]}}
```

Six native preset options: none (flat), concrete, brick, steel, asphalt, tile. The last five are the original procedural preview textures already used by both graphics backends. The RGB values follow the existing World mesh tint convention and are each finite 0..1. Alpha is set to 1. These are opaque preview materials, not PBR. Unknown fields, invalid versions, malformed metadata and invalid values are rejected. Asset IDs, rename, move, copy, trash and registry behavior use the existing policy. Editing requires an existing valid material; malformed files are not silently replaced. The same native asset bridge supplies all descriptors. No shader paths, user scripts or native plugin execution are accepted.

Content Browser: right-click empty area in Project Content -> Create Material asset. Set the name, preset, tint and Save. Double-click a valid material to edit. Select an entity with Mesh Renderer, right-click material -> Assign to Selected Entity. Both RGB tint and surface preset are applied as one World batch transaction; the primitive, geometry asset, transform and other components remain untouched. Undo/Redo work through existing World history. The assigned values are stored in the level, survive save/reopen and do not depend on the material file remaining present. Editing an asset does NOT update existing meshes until reassigned. Asset edits are independent of scene undo history. No assignment to Brush-only entities or multi-selection in this stage. No texture import, node graph, live material preview sphere, transparency or PBR parameters. Color tiles are tint swatches, not rendered thumbnails.

## Install & verify
Close the editor, extract patch at project root. Use the single existing `Build-And-Run.ps1`:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless
```

Incremental rebuild is required for the new native contract and asset handler. No output cleanup or additional build script needed. CTest discovers materials.descriptor in desktop and headless. The existing native-assets test now checks material creation, resolution, duplicate and traversal rejection, update, ID-preserving rename, single transaction, actual offscreen GL pixel changes, undo/redo, export/load and corrupt metadata rejection. Native Vulkan visual parity remains a manual acceptance check in addition to the pre-existing automated HWND tests. Windows test execution is required before acceptance.

## Local QA
76/76 Node tests passed on reconstructed accepted baseline plus patch. Three new JS tests cover native dispatch, transaction payload and recovery after a failed save. Portable GCC C++20 test passed; six presets and twelve rejection cases. Actual Windows/MSVC, native GPU, full TS typecheck and production build not executed in this environment. Do not treat mock tests or TypeScript syntax checks as full desktop validation.

## Manual acceptance
Create, edit and assign two distinct materials to existing primitives in a disposable project. Verify Lit/Unlit, color and texture on GL/Vulkan; Ctrl+Z/Y restores both properties at once; save/reopen and reassign after asset edit; invalid metadata is shown as invalid and cannot be assigned; old projects still open; confirm the editor UI and native HWND have no regressions. Keep Stage 12 blocked until accepted.
