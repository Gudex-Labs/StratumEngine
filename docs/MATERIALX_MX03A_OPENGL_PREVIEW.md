# MX.03a — Native MaterialX OpenGL Preview

Base: accepted MX.02, after both MX.01 cleanup patches. This is a native rendering vertical slice, not the full MX.03 acceptance. No legacy graph compiler or editor is reintroduced.

## Runtime contract

- Assets generates and validates MaterialX 1.39.4 documents with upstream ShaderGen. One exact-XML report is cached; current texture IDs are validated even on cache hits.
- `stratum.graphics.materialx` v1 provides mesh/program/draw operations without changing the established renderer service ABI. The driver compiles the original generated vertex/fragment pair. Active attributes and uniforms are checked against the implemented native binding contract; unsupported resources fail explicitly.
- `stratum.render.demo.materialx_preview` v1 renders the built-in sphere, cube and plane. Preview geometry supplies tangent and bitangent streams. Native frame matrices, camera position, directional light, independent texture handles and the existing HDR output path are used. A single preview program is cached by generated source and sampler layout. A new program is linked before replacing the previous one.
- `materialThumbnail` accepts `{primitive, materialx: assetId, camera?: {yaw,pitch,distance,panX,panY,lightYaw,background}}`. Native Assets resolves and generates the trusted document; the caller cannot supply shader source. The response identifies execution as `materialx`, backend as `OpenGL`, includes a 192x192 BMP data URL and `compiled` (1 for a new linked program; 0 for reuse). Legacy descriptor previews remain available independently.
- Texture IDs are mapped to existing native resources, preserving the existing import color-space and sampler settings. Missing or over-budget resources fail explicitly rather than substituting a descriptor material. Reimport and camera changes do not require relinking unchanged generated code.

## Supported scope

Opaque Standard Surface preview subset, with the tested Image/color3, Image/float, Image/vector3 and normalmap nodes, metalness, independent texture bindings, analytic tangent frames for preview primitives, direct lighting. No claim that every NodeDef in the library can execute yet. Transparent/connected opacity, transmission, subsurface and thin-walled materials are rejected by the current preview compatibility contract; unsupported active uniforms or vertex attributes also fail. No IBL, MaterialX shadows, mirrored-UV Brush tangent generation, arbitrary mesh execution, `.mtlx` assignment to World/Brush, Vulkan MaterialX execution, or graphical Material Editor in this patch. The ordinary viewport and Texture Editor remain in place. Vulkan MaterialX preview requests explicitly fail rather than showing an unrelated descriptor preview.

## Validation

Local Linux: 102 Node tests; native MaterialX XML/NodeDef/ShaderGen tests; integrated Device + RenderDemo + actual pinned MaterialX static libraries and Mesa llvmpipe OpenGL 4.5. A temporary POSIX platform adaptation and fixture texture service were used for the native GPU harness; Windows import/runtime was not exercised locally. Three map changes altered 5008 / 5010 / 4815 pixels (at least three RGB levels); center red/blue channels changed from 172/23 to 23/172. Renderer shutdown reported live=0, errors=0, high=0, medium=0. These are fixture results, not physical-GPU benchmarks.

Windows acceptance: overlay the patch and run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless`. Existing `native-assets` now imports three actual TGA files, creates/saves a MaterialX document, renders actual pixels, changes each resource via Reimport, checks the program cache, camera, primitives, rejection and World isolation. Look for `PASS native MaterialX OpenGL ShaderGen, independent map pixel changes, camera, cache, rejection and World isolation`. The new test has not yet been run on Windows. No CTest or Node tests were removed. No new dependencies or changes to project file format.

Next gates: Vulkan native preview and then native scene integration (both APIs), before claiming MX.03 complete. Continue to MX.04/MX.05 only after the rendering gates are accepted.
