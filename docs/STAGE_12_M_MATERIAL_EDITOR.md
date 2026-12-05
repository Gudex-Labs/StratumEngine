# Stage 12.M — Material Editor (extension before Stage 13)

Stage 12.1 and 12.2 HF03 were explicitly accepted. This additional gate is not a new main stage in the 50-stage roadmap. Do not start Stage 13 until the author accepts this gate. The requested reference is Unreal Engine Material Editor. Use independent Stratum implementations, not Unreal source, assets, branding or runtime dependencies. This document is a functional comparison and staged engineering plan, not a claim of complete UE parity.

## Official reference / requirements

Epic documentation, read 2026-12-05 (current pages labelled UE 5.9):

- UI: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-material-editor-ui — menu, toolbar, preview, Details, Material Graph, Stats, Palette; graph mouse controls and shortcuts.
- User guide: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-material-editor-user-guide — create, place expressions/functions, connect, compile, save, apply, live update, errors, search.
- Inputs: https://dev.epicgames.com/documentation/en-us/unreal-engine/material-inputs-in-unreal-engine — Base Color, Metallic, Specular, Roughness, Anisotropy, Emissive Color, Opacity, Opacity Mask, Normal, Tangent, World Position Offset, Subsurface Color, Ambient Occlusion, Refraction, custom data and UVs, attributes.
- Properties: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-material-properties — domain, blend, shading, physical material, usage, lighting, translucency, post process, settings.
- Preview and apply: https://dev.epicgames.com/documentation/unreal-engine/previewing-and-applying-your-materials-in-unreal-engine — realtime mesh preview, environment, Apply/Save, scene parameter changes.
- Expressions: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-material-expressions-reference — expression taxonomy and per-node behavior.
- Functions: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-material-functions-overview — reusable graphs, function IO, dependency tracking.
- Instances: https://dev.epicgames.com/documentation/en-us/unreal-engine/instanced-materials-in-unreal-engine — named parameters, inherited overrides, runtime changes without recompilation when possible.
- Parameter collections: https://dev.epicgames.com/documentation/en-us/unreal-engine/using-material-parameter-collections-in-unreal-engine — shared values.
- Layers: https://dev.epicgames.com/documentation/en-us/unreal-engine/using-material-layers-in-unreal-engine — composable material attributes and layers.
- Material overview including Substrate: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-materials.

## Gate plan

| Substage | Scope | Exit criteria |
| --- | --- | --- |
| 12.M.1 | Separate editor, graph document, initial expressions, native material thumbnail | Save/reopen, edit connections/values, native lowering, graph validation, real native pixels, old resources remain valid |
| 12.M.2 | Professional editor UX and preview viewport | Native OpenGL and Vulkan interactive sphere/cube/plane preview, orbit/pan/zoom, environment controls, preview mesh, live update, docking/panels, context search, comments/reroutes, multi-selection, copy/paste, duplicate, undo, fit, find and shortcuts; no fake preview |
| 12.M.3 | Typed shader graph IR and compiler | Float/vector/texture/sampler types, explicit conversion rules, DAG validation, deterministic generated shaders for GL and Vulkan, diagnostics per node, shader cache/variants, real shader stats, code viewer, safe limits and fallback |
| 12.M.4 | Surface PBR and expression catalogue | Base Color, Metallic, Specular, Roughness, Normal, Emissive, AO and UV, color space and texture sampling/mips, arithmetic, vector, interpolation, masks, texture coordinates, panner, rotator, time, world/object/camera data, gradients/noise; pixel tests and parity |
| 12.M.5 | Material domains, blend modes and advanced shading | Opaque, masked, translucent, additive and other supported blend modes; Lit/Unlit and supported models; opacity, normal/tangent, WPO, refraction, additional physically meaningful inputs, transparent sorting and pipeline validation. Gate features requiring additional rendering capability explicitly rather than faking controls |
| 12.M.6 | Reuse and live propagation | Named scalar/vector/texture/static parameters, material functions, material instances and parameter groups, collections, layers/blends, dependency cycle validation, scene asset references and propagation, runtime parameter updates |
| 12.M.7 | Acceptance and audit | Complete capability matrix against references, real end-to-end rendering tests on both APIs, migration and performance; document unsupported engine-specific features and dependencies for explicit author decision before Stage 13 |

UE-specific nodes for landscape, skeletal meshes, particle systems, post-processing, virtual textures, lightmass, substrate/BSDF, specialized platforms, etc. require corresponding engine functionality. They cannot be declared working before underlying support exists. Catalogue each as implemented, planned or dependency-blocked; no silent no-op expressions. Complete parity is not delivered by this patch.

## 12.M.1 delivered

- Content Browser Create Material asset or double-click existing material/texture opens a dedicated Electron window. Previous modal editor removed; shared material type/swatch retained. Main editor layout unchanged. One project-bound material window at a time; close it before closing the project or switching graphics API. Parent listing refreshes on close after save.
- Dark UI follows the reference layout: native-preview panel and Details left, graph center, Stats below, Palette right. Functional graph zoom, pan, fit, selection, drag node, palette drag/click, context creation, connect input/output, Alt-click disconnect, delete, duplicate, undo/redo. Ctrl+S save, Ctrl+Z/Y undo/redo, Ctrl+D duplicate, Home fit, Space compile. Live Update is debounced.
- Graph document version 1; material file envelope version 2 has `format`, `version`, `graph`, and compiled legacy `material`. Native C++ re-evaluates graph on every parse and checks descriptor cache equality. Version 1 legacy files remain readable; opening synthesizes an equivalent graph; migration occurs only after explicit Save. Invalid graphs cannot overwrite assets. Native `resolve` returns graph only for graph assets; listing remains compact.
- Native CPU lowering supports a bounded 32-node/64-link DAG. Constant, Scalar Parameter (default only, not runtime named override), Vector Parameter (RGB default only), Texture Sample (one existing texture reference), Surface Preset, Multiply, Add (constant only, saturating), One Minus (constant only). Only Base Color is functional. One sampled texture or preset times constants can lower to the Stage 12 opaque albedo descriptor; unsupported combinations are rejected, not silently ignored. Other displayed root pins are disabled; not supported. No generated HLSL/GLSL/SPIR-V yet. Stats are graph counts/errors, not shader instruction counts.
- Independent `stratum.render.demo.material_preview` v1 renders native Sphere/Cube/Plane to 192x192 target through existing OpenGL thumbnail path, including imported texture and tint. Readback confined to thumbnail, not scene viewport. It uses OpenGL even when scene viewport uses Vulkan. No interactive native preview camera or Vulkan-specific preview rendering yet.
- Existing assignment and scene serialization unchanged; reassign saved material to existing scene objects/Brush faces to update snapshots. Live propagation and material instances are later gates.
- Project assets remain subject to the existing registry and path guards. Child preload exposes only narrow graph-specific IPC; sender identity, exact frame URL, project owner and input budgets checked. No node integration in child. Atomic native metadata writes.

## Verify 12.M.1 on Windows

1. Close editor, extract patch over Stage 12.2 HF03. Run the existing Build-And-Run.ps1 -VulkanPreview -Headless.
2. Expected 87 Node.js tests; existing 77 Release / 53 Headless CTest counts retained. New checks within materials.descriptor, vulkan.provider_scene and native-assets. Windows WIC, MSVC, physical GPU and real Electron window must be checked locally. Portable CPU tests are not proof of GPU rendering.
3. Open test project, right-click blank space in Content Browser > Create Material asset. Separate window opens. Set name M_Graph_Test in Details, select Vector Parameter, edit color, inspect preview, add Constant and Multiply, connect Vector/Constant to Multiply A/B and Multiply Result to Base Color. Save (Ctrl+S). Close and reopen; nodes, wires and values persist. Drag saved material to a cube and check actual scene pixels.
4. Import a PNG as in Stage 12.2, double-click texture to create new material; seeded graph should contain Texture Sample and Multiply. Change texture, tint and preview mesh; check actual preview. Save and assign to mesh/Brush surface.
5. Delete a required Multiply input: Stats shows native compile error; Save must not overwrite the last valid graph. Undo and save again. Try closing unsaved graph; discard confirmation must appear. Verify previous material files open and can be migrated. Verify main viewport remains interactive and project settings/graphics switch work after closing the material window.
6. Existing Build-And-Run script extended only to hash changed native graph inputs and the preview contract/manifest. No additional scripts.

## 12.M.2b.1 update

12.M.1 and 12.M.2a accepted. Live material assignment was pulled forward from M.6 in response to the author's bug report, along with panel layout persistence. See `STAGE_12_M_2B_1_LIVE_MATERIALS_WORKSPACE.md` for current behavior and migration. M.2b.2 remains required for Vulkan preview; the OpenGL thumbnail path is unchanged.

## 12.M.2b.2 update

12.M.2b.1 accepted (25/25). Material Editor preview uses the currently running native bridge. The Vulkan bridge now collects the same native material view through an independent RenderDemo/Gallery and renders to a 384×384 offscreen Vulkan HDR/depth target with FXAA and sRGB output. No HWND, swapchain or presentation is required by this material target. The ordinary OpenGL bridge retains its existing 192×192 path. The preview intentionally uses bounded bitmap transfer to the Electron material window; the main HWND viewport remains readback-free. See `STAGE_12_M_2B_2_NATIVE_VULKAN_PREVIEW.md` for limitations and Windows acceptance. No new shader graph/PBR semantics or arbitrary docking are introduced. Next: M.3 after explicit approval.

## 12.M.3a update

12.M.2b.2 HF01 accepted (27/27). M.3 is split into typed IR/source compilation/SDK validation (M.3a) and actual native shader execution/caching (M.3b). M.3a introduces deterministic OpenGL/Vulkan GLSL generation, binding metadata, a code viewer and real opt-in SDK SPIR-V compilation. The scene and preview still use the previously accepted material descriptor. Additional PBR inputs are not enabled before M.3b. See `STAGE_12_M_3A_SHADER_GRAPH_COMPILER.md` for acceptance and limitations.

## M.3b integration checkpoint

M.3a accepted. M.3b split into M.3b.1 OpenGL native execution (linked scene and unsaved preview, program cache) and M.3b.2 Vulkan native pipeline execution. Existing descriptor path stays available; new PBR expressions remain disabled until both APIs execute graph shaders. See `STAGE_12_M_3B_1_OPENGL_GRAPH_EXECUTION.md`.

## M.3b.2 execution checkpoint

M.3b.1 accepted (29/29). The optional Vulkan backend now integrates generated Base Color graph SPIR-V into its existing scene pass, indexed ranges and separate material preview. Actual Windows GPU acceptance remains required. See `STAGE_12_M_3B_2_VULKAN_GRAPH_EXECUTION.md`. Next gate after approval: M.4 PBR and material expressions; no additional PBR pins enabled in M.3b.2.

## M.4a checkpoint

M.3b.2 HF01 accepted (33/33). M.4a activates five additional PBR output pins with constant typed expressions, shared GGX direct lighting and approximate ambient in both native backends, retaining legacy appearance for graphs without these pins. See `STAGE_12_M_4A_PBR_SURFACE.md`. Normal maps, linear data textures, multiple bindings and extended expressions are separate M.4 gates; no unsupported controls presented as working.
