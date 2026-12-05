# MX.03b — Native MaterialX Vulkan Preview

Base: accepted MX.03a. This patch implements the Vulkan offscreen preview only, not World/Brush assignment or the graphical Material Editor.

## Execution
- MaterialX VkShaderGenerator produces upstream vertex and fragment GLSL; Shaderc compiles them to Vulkan 1.1 SPIR-V. No rewriting of the MaterialX shading model.
- SPIRV-Reflect (Apache-2.0, installed SDK source) discovers descriptor bindings, vertex attributes and uniform offsets; the adapter writes camera matrices, normal matrix, directional light and MaterialX public values to the reflected layout. Unknown bindings/types fail explicitly. The preview profile allows one set, independent fragment sampler2D resources and bounded uniforms. Shadergen currently disables IBL/refraction; only the opaque Standard Surface profile is accepted.
- The native RenderDemo supplies geometry, tangent/bitangent, stable resource IDs and texture settings using a CPU capture provider. Vulkan uses the same texture upload/mipmap/sampler implementation as its existing preview, without an OpenGL rendering fallback. Original dimensions and sRGB/linear format are retained. Preview renders into the native HDR/depth and post-processing targets (384x384 final BMP). The main HWND is unchanged.
- One current VkPipeline cached by vertex and fragment source. New texture content, camera or public uniform values do not require rebuilding it when source is identical. Image resources are keyed by captured shared image identity. Fence completion precedes resource replacement; teardown destroys descriptors, buffers and pipelines. One extra preview device active at a time. Preview readback is bounded; main viewport does not read pixels.

## Acceptance
Run the existing `Build-And-Run.ps1 -VulkanPreview -Headless`. The new `vulkan.materialx_capture` CTest uses real MaterialX generation and RenderDemo, no GPU. `materials.materialx_vk_bindings` builds real SPIR-V and verifies four reflected uniform blocks, three samplers and numeric values. `native-hwnd-vulkan` imports three independent TGA maps, changes each through Reimport, compares pixels, checks pipeline reuse, camera/geometry, rejection, release/reopen, World isolation and no main viewport readback. It saves BMP samples and metrics into the existing QA result directory. Success log: `PASS native MaterialX Vulkan ShaderGen, independent map pixels, pipeline reuse, release/reopen and World isolation`.

Local Linux validation: 102/102 Node.js tests; three existing Vulkan CPU provider tests; new CPU capture test (three separate maps, differing dimensions, tangent basis, cache, revision, camera rejection). C++ syntax check used genuine Vulkan headers and temporary platform/Shaderc/Reflect API stubs, not real SDK compilation. Windows MSVC, actual Shaderc/SPIRV-Reflect tests and physical GPU tests require acceptance. No GPU measurements are claimed here.

Remaining: scene integration for both APIs (MX.03c), IBL, transparency and other passes, editor, instances/functions, async compiler and persistent cache. This is an isolated synchronous preview, not the final material system.
