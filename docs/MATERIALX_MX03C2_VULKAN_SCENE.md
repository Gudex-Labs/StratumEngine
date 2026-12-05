# MX.03c.2 — Native MaterialX Vulkan Scene Integration

Prerequisite: accepted MX.03c.1. This incremental patch connects the existing native MaterialX Asset/ShaderGen pipeline to the production Vulkan HWND Lit scene. It does not restore the retired compiler or introduce another material format. OpenGL and offscreen MaterialX Preview remain independent and unchanged in behavior.

## Architecture

- The new `stratum.graphics.materialx_vk_scene` capability is exposed only by the Vulkan capture provider. The existing OpenGL scene ABI and ordinary preview descriptor remain valid. `StratumMxVkProgramDesc` carries the trusted upstream ShaderGen report (both interfaces, source and resource metadata) through the new capability; no Electron-supplied shader source is accepted.
- Real RenderDemo captures individual MaterialX draws with local tangent geometry, model matrices and independently resolved shared texture resources. World/Brush keep their existing stable material asset IDs. Brush source UVs and tangent frame creation are shared with the accepted OpenGL implementation.
- The captured fallback geometry remains in the ordinary CPU batch for opaque shadow casting and as a visible diagnostic if a MaterialX draw cannot be prepared. Tagged ranges must not coalesce with ordinary geometry or other MaterialX draws.
- Shaderc and the already configured SPIRV-Reflect compile/reflect the upstream Vulkan shader. Pipelines are shared by identical vertex and fragment source (up to 64 current unique sources). Each captured draw receives its own descriptor set and reflected uniform buffers; the shared pipeline has no unused preview resource set. Material parameters are taken from the corresponding draw's report, not the first material with the same shader source.
- The native HDR render pass records each MaterialX draw at its tagged range, then restores the standard pipeline, lighting descriptors, push constants and geometry bindings for subsequent ordinary draws. Geometry is retained in the opaque CSM caster pass; **receiving CSM shadows is not yet supported by MaterialX**. The existing post-processing, grid, overlay and zero-readback main viewport paths remain in use.
- Shared Vulkan image cache retains referenced resources across reimports. Before recording, previous frame fence completes; old draw resources are released and new resources prepared on submission invalidation. Camera-only frames update reflected uniforms without shader compilation or geometry upload. Scene invalidation rebuilds draw resources; unchanged shader sources retain pipelines. Swapchain/render-pass recreation clears pipelines and draw resources. No disk cache or asynchronous compilation yet.
- Bounded capture budget: 512 MaterialX draws, 100,000 vertices and 300,000 indices per capture, up to 16 images per shader contract, subject to physical-device limits. Excess per-draw capture budget or GPU preparation failure uses a visible diagnostic fallback, not a successful MaterialX result. `stats.materialXScene` exposes draws, failures, compiles and live pipeline count. Failure count covers rejected captures and unsuccessful GPU preparations; missing assets detected before capture are logged by RenderDemo.

## User workflow

In Vulkan Lit, select an object and use Assign to Selected Entity on an existing `.mtlx` resource. For Brush, use its existing Surface controls and Apply Surface. Creating a material and changing its name work as in MX.02. The new visual Material Editor is still planned for MX.05. For automated testing, native Assets requests create/save the graphs. Diagnostic view modes use the existing geometry/diagnostic rendering rather than executing the MaterialX surface model.

## Verification

Local results:
- Node.js: 103/103 PASS.
- Existing Vulkan CPU provider tests: 3/3 PASS (provider scene, editor integration, shared World).
- Expanded `vulkan.materialx_capture`: PASS with actual MaterialX 1.39.4 ShaderGen, actual World and RenderDemo, fixture asset/texture services. Mixed scene: two objects using one document, a Brush using a second document, ordinary object. Distinct transforms, independent reports, three texture resources, shadow range coverage, camera/resource reuse, texture and asset removal/recovery, assignment undo and level reload. Existing preview capture checks remain enabled.
- OpenGL native regression on Mesa llvmpipe 4.5: 8772 changed pixels per independent cube map, 11539 for linked Brush; teardown reported zero GL errors and zero live GPU resources. Uses a temporary local platform adapter and fixture asset services.
- Vulkan source syntax: PASS against real Vulkan headers, with test-only shims for Win32, Shaderc, SPIRV-Reflect and the platform editor window. This is not a Windows build or GPU execution test. The shims are not part of this patch.
- `node --check UI/Electron/tests/native-hwnd.cjs`: PASS.

Windows acceptance: the existing Native HWND Vulkan QA retains all previously accepted tests and adds projected-region checks on the real desktop HWND. It creates two MaterialX materials with independent three-map texture sets, checks red/blue separation, changes only the target's Base Color/Roughness/Normal, checks the unchanged reference objects and pipeline reuse, edits a material parameter, and checks a linked Brush top face and unchanged UV data. It records actual viewport captures and native MaterialX counters. This new test was not run locally; Windows MSVC, Shaderc/SPIRV-Reflect, Vulkan validation and physical GPU pixel results are pending user acceptance.

Limitations: opaque Standard Surface only. No IBL, CSM receiving, transparency, arbitrary imported meshes, Material Editor, or shader background compilation yet. No new third-party dependencies. Next after acceptance: MX.04 PBR & Lighting.

## Build

`powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless`
