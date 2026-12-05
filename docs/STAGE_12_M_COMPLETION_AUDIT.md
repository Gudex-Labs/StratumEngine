# Stage 12.M — audit of StratumEngine(3).zip and completion package 01

Audit basis: the supplied archive, not the older repository or the historical QA report. The archive includes the pinned dependency sources/cache and project source but no Windows build outputs or referenced `out/qa` logs. Historical test results in MATERIAL_SYSTEM_PROGRESS.md cannot be independently verified from this archive.

| User backlog | Archive evidence / actual state | Package 01 |
|---|---|---|
| 2. Full-resolution Vulkan textures | `provider.hpp`, `preview_device.hpp`, `preview.frag`: per-image VkImage, RGBA8 sRGB/linear and RGBA16F, per-material descriptor sets (8 slots); no longer a fixed 256x256 array. RenderDemo still had 8 imported IDs per entire frame. | Removed obsolete global cap; bounded per-submission-safe LRU, 128 entries, estimated pixel/mip storage 512 MiB per RenderDemo instance. No silent v2-to-v1 downsample. |
| 3. Texture pipeline | `texture_import.cpp`, `texture_asset.h`: DirectXTex PNG/JPEG/BMP/TGA/DDS/HDR, DDS decompressed, no EXR/cubemap/BC GPU upload; v1/v2. | v3 settings, aspect-preserving max size, independent U/V addressing, mip toggle, filter, anisotropy and flip green. BC/EXR/cubemap remain open. |
| 4. Texture Editor | `ContentBrowser.tsx`, Electron entrypoints: no independent texture window. | Dedicated sandboxed editor, channel inspection and CPU mip preview, settings Save/Reimport, stable ID. Compression remains uncompressed. |
| 5. Normal Mapping | `material_graph.hpp`, scene shaders: no active normal-map input/TBN. | Linear RGBA8 green-channel authoring control only; actual TBN, strength and mirrored UV remain open. |
| 6. IBL | `scene_shader.hpp`, scene fragments: direct PBR, approximate ambient. | Unchanged; cubemaps, irradiance, prefiltered specular and BRDF LUT remain open. |
| 7. Extended graphs | Graph v2, Texture Channel (RGBA), up to eight distinct maps, subset of MaterialX in `modules/Materials/src/materialx.cpp`. | Existing capability preserved; broader typed/UV/spatial/procedural expressions remain. |
| 8. Advanced render modes | No complete blend/domain/transmission paths. | Unchanged. |
| 9. Instances | No complete instance resource/editor/runtime. | Unchanged. |
| 10. Functions/layers/collections | No complete authoring/runtime. | Unchanged. |
| 11. Compiler/resource management | MaterialX function generation, Shaderc, in-memory caches; no full background compiler/disk cache/reflection/VMA. | Texture LRU and sampler contract only. |
| 12. Editor and preview | Existing custom React graph, window layout and native sphere/cube/plane preview; no Dockview dependency in package.json. | Texture Editor added, existing graph remains unchanged. |
| 13. Showcase and QA | Five material examples in examples/MaterialShowcase; historical QA referenced but logs absent. | Extended native asset/preview tests, no claim of final showcase. |

## Dependency verification

`cmake/dependencies.lock.json`: the four cached archives' SHA-256 hashes match the recorded values. MaterialX v1.39.4 (Apache-2.0; bundled pugixml 1.9), DirectXTex may2026 (MIT), SDL3 3.4.20 (Zlib) and JSON 3.12.0 (MIT). No new dependency introduced.

## Implemented contract

See MATERIAL_TEXTURES.md for authoring and format. `StratumTextureSettingsFunctions` is a new service, leaving v1/v2 texture asset functions intact. `StratumTextureDescEx` is a size-tagged extension of the existing graphics descriptor; legacy callers keep their semantics. Texture settings are applied on the native CPU resource preparation and in both GPU upload paths. CPU inspection uses a bounded 256-axis RGBA8 buffer; it is not a readback of actual GPU mip levels. HDR inspection clamps to LDR. GPU capabilities may limit mips/anisotropy/filtering. The 512 MiB budget estimates raw storage with mips, not actual device allocation, and is per RenderDemo instance, not a global GPU memory manager. Resource pressure displays a diagnostic checkerboard and logs a warning. No streaming or GPU compression introduced.

## Tests

Local Linux: Node.js 109/109, texture_pixels_tests, renderer descriptors and geometry passed; syntax-only C++ checks for RenderDemo, renderer resource code, Assets module and Vulkan CPU provider passed. TSX syntax/transpile only. Existing CTest cases extended; no new CTest registrations. Windows/MSVC, DirectXTex import/resize execution, full TypeScript/Vite build, physical OpenGL/Vulkan and HWND QA remain unverified. New Windows native tests cover source pixel preservation, settings persistence/reimport, linked texture updates and native OpenGL/Vulkan preview pixels. Run existing Build-And-Run.ps1 -VulkanPreview -Headless; do not claim acceptance until it succeeds. No editor screenshot or actual GUI test in the Linux environment.

## Remaining work grouping

02: GPU BC texture formats, EXR and cube resources; normal maps/TBN/strength and mirrored UV on meshes and brush surfaces.
03: HDR IBL, procedural and typed MaterialX expressions, UV and spatial inputs.
04: Render state variants and advanced domains; real transparency, alpha mask, two-sided, decals and other supported passes.
05: Instances, functions, layers, collections and dependency propagation.
06: Background compiler, persistent caches, reflection, VMA and professional graph/preview/workspace integration.
07: Showcase, cross-API regression and final acceptance. These are planned groups, not completed features. No Stage 13 work until this gate is accepted.
