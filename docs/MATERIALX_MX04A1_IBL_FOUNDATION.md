# MX.04a.1 — MaterialX native HDR IBL foundation

Prerequisite: accepted MX.03c.2. This patch enables the official MaterialX 1.39.4 `SPECULAR_ENVIRONMENT_FIS` generator in both backends. It adds a fixed, procedural Z-up studio environment, not user-editable HDRI selection. Both paths consume the upstream BRDF/lighting code. No legacy graph compiler, new third-party library, or asset schema change.

- Two independent scene-linear RGBA16F latitude-longitude maps, 64x32 each: radiance with full mip chain (7 levels on a supported device), diffuse irradiance without mips. The latter is the analytic normalized cosine convolution of the degree-two synthetic studio environment. It is not a generic HDRI convolution tool.
- Shared native texture upload/cache, wrap U and clamp V, trilinear radiance sampling, immutable environment maps survive ordinary texture reimport. They can be evicted by the existing bounded cache when not pinned.
- MaterialX receives identity world-to-environment transform, 8 filtered importance samples and linear intensity 0.6. OpenGL uses active uniforms; Vulkan binds reflected private samplers and packs the environment matrix/scalars at reflected offsets. No public asset file references are invented for private engine resources.
- Existing 16 authored image references plus 2 private environment sampler slots. The size-tagged internal `StratumMxDraw` packet grows; rebuild all consumers together. Runtime checks physical sampler budgets and rejects over-budget programs. Vulkan HDR mip availability follows the existing image format capability path (sampler LOD clamps on a device without blit support).
- FIS evaluates specular environment integration in the upstream shader. This is not split-sum prefiltered cubemap + BRDF LUT. Custom HDRI import/selection, prefilter optimization, environment rotation/intensity UI, CSM receiving, transparency and asynchronous shader compilation are not implemented here. No claim of production performance on GTX 1050 Ti.

## Local verification

- 103/103 Node.js tests, real MaterialX XML/catalog/ShaderGen asset tests, all three existing Vulkan CPU provider tests, updated mixed scene capture and MaterialX resource capture: PASS. Capture checks three authored maps plus two private HDR maps, independent data/format/mip settings and reuse across camera/reimport.
- Integrated real MaterialX + World + RenderDemo + Device on Mesa llvmpipe GL 4.5 using a temporary POSIX platform adaptation and fixture texture service: PASS. For +X-facing cube with light yaw 180 degrees, pitch 0 and black background, diffuse-only nonemissive material center RGB 167/165/185; fully metallic center RGB 170/171/200. Both contribute without direct incident light. Three independent preview maps changed 5233/5233/5211 pixels. Scene map changes 8772/8772/8772; Brush 11539 pixels. No GL errors; renderer teardown live=0. These are software-rendered fixture values, not hardware benchmarks.
- Vulkan syntax check using real Vulkan headers and SDK stubs: PASS. Full MSVC/TypeScript/Shaderc/SPIRV-Reflect and physical Vulkan GPU execution are untested locally.
- Native Assets and Native HWND Vulkan QA now exercise real diffuse and metallic IBL on a face without direct light, and restore the fixture document before subsequent scene tests. JS syntax checked, actual Windows execution pending. The existing GPU regressions remain enabled.

## Windows acceptance

Overlay on MX.03c.2 and run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless`. Look for `PASS MaterialX OpenGL HDR diffuse irradiance`, `PASS MaterialX Vulkan HDR diffuse irradiance`, and corresponding `HDR specular environment` log lines. Check performance and absence of Vulkan Validation errors. No new dependency installation.

Next: MX.04a.2 selectable HDR environments and environment processing/quality controls; MX.04b CSM receiving; MX.04c real masked/translucent/additive/two-sided pipelines; MX.07 background compilation and disk cache. Transmission/refraction are separate render-path requirements, not implied by ordinary translucency.
