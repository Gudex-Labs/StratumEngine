# MX.02 — Native MaterialX asset and ShaderGen

Baseline: accepted MX.01 Reset 01 + Reset 02. No legacy graph compiler or Material Editor is reintroduced. The existing Texture Editor, renderers, old descriptor display and user assets are retained. No new third-party dependencies; uses pinned MaterialX 1.39.4 (Apache-2.0) and its packaged standard library.

## Authoritative asset

The native authoring asset is a `.mtlx` XML document. MaterialXCore, MaterialXFormat and MaterialXGenGlsl own graph semantics, XML I/O, standard definitions and the GLSL generation. Stratum owns stable project asset IDs, file policy, registry operations, UI and GPU binding/lifetime. This is not a second graph language or an expression compiler.

In Content Browser, right-click a project folder's asset area and choose **Material**. The native registry publishes a default Standard Surface + Surface Material document under `NewMaterial.mtlx` (unique suffixes if necessary) and returns the new ID and fresh listing in the same response. The selected card immediately enters inline naming; Enter/blur commits, Escape retains the default name. No material editor is opened automatically. Existing rename/move/copy/trash operations retain the project registry contract. MX.02 does not assign a `.mtlx` to a scene or pretend to render it; editing/runtime follow MX.03–MX.05.

## Commands (native asset RPC)

| Command | Arguments | Result |
|---|---|---|
| `createMaterialX` | `{folder}` | `{id,items}` |
| `materialxCatalog` | `{offset,count}` (1–16 per page) | `{total,offset,items,status}`; stock NodeDef metadata, not a GPU capability matrix |
| `materialxRead` | `{id}` | Canonical `xml`, original `originalXml`, node count, project texture IDs, format/version |
| `materialxSave` | `{id,expectedXml,xml}` | `{id,xml,items}` after validation of both ShaderGen outputs and atomic file replacement; rejects stale original XML |
| `materialxGenerate` | `{id,xml?}` | full OpenGL and Vulkan vertex/fragment GLSL; ordered ShaderGen stage interface blocks and ports; resource IDs; `execution: not-executed` |

The executable-relative `materialx/libraries` directory is the upstream packaged resource root. No IPC-provided resource/library/shader paths. Project documents may use stock node definitions; `.mtlx` filename inputs refer to stable Stratum texture IDs, not arbitrary file paths. A registry-backed save or generation validates references against the current project's texture assets. Missing IDs can be inspected for future repair but cannot be compiled or saved as valid. Raw `.mtlx` is not yet a portable interchange package because filename inputs contain internal resource IDs.

MX.02 accepts flat documents in version 1.39 with one connected surface material, max 128 nodes/1024 explicit inputs/64 graph traversal levels/16 distinct texture IDs/12,000 XML bytes. Includes, custom implementations, custom definitions, external filename paths and user-defined nodegraphs are excluded until an appropriate authoring/import policy exists. Upstream validation plus explicit connection and cycle checks run before generation. The catalog is 782 stock definitions with GLSL implementation candidates in the local pinned library; it is not a claim that all candidates can be rendered. The upstream XML reader normalizes documents; it is not a lossless text editor. The request/response size caps are also enforced by the existing IPC.

## ShaderGen contract

Generate both targets using `GlslShaderGenerator` and `VkShaderGenerator`, one registered upstream directional light type (ID 1), explicit tangent/bitangent input when required, no environment lighting in this initial generator profile, no sRGB output encoding or implicit texture colorspace transform (runtime is responsible for resource formats). Transmission mode uses upstream opacity approximation rather than environment refraction; no claim of transparent rendering. The host must supply matrices, camera, light data, per-material values, texture bindings, correct vertex attributes and framebuffer/render-state contracts in MX.03. ShaderGen metadata contains symbolic variables, types, values, source graph paths and interface blocks; it is not SPIR-V reflection, numeric descriptor layout or packed uniform buffer offsets.

## Verification

- `materials.materialx_asset`: real linked upstream library; default creation, canonical round-trip, catalog, three separate image IDs, native `normalmap`, explicit bitangent input, full ShaderGen for GL/Vulkan, graph position invariance, rejects bad paths/types/cycles/custom definitions/include/file prefixes/missing surface/size limits.
- `materials.materialx_asset_sdk` (Vulkan build only): compiles generated Vulkan vertex and fragment source with SDK glslc targeting Vulkan 1.1, verifies SPIR-V magic. Must pass on Windows; SDK compiler unavailable locally.
- `native-assets`: creates two unique materials with fresh listings, inline rename contract (stable ID), three registered textures, real XML save/read/generate, stale edits/foreign IDs/external filenames rejected, move preserves ID and bytes, no World mutation. Windows integration not run locally.
- Node unit tests: 102/102 passed locally; TSX transpile passed (full TypeScript typecheck requires installed project npm dependencies).
- Local GCC linked MaterialXAsset tests against actual built MaterialX 1.39.4: PASS. OpenGL source generated with three maps, compiled and linked through Mesa 25.0.7 llvmpipe GL 4.5: PASS, no GL errors. This is standalone shader compilation/link, not integrated drawing or hardware GPU.
- Existing portable descriptor/texture/provider tests from MX.01 remain unchanged. No previous tests have been removed or weakened by MX.02.

## Installation

Overlay MX.02 ZIP onto the accepted MX.01 project. Run existing `Build-And-Run.ps1 -VulkanPreview -Headless`. No full clean, no changes to project format of old descriptors, no extra dependency installation. CTest adds one in both profiles and one extra in Vulkan Release. The full Windows build, actual Vulkan SPIR-V compilation, native asset registry integration and visual Content Browser verification are the acceptance gates.

Next MX.03: execute upstream generated shaders with Stratum native GPU interfaces; real reflected bindings, independent resource samplers, vertex attributes and tangent/bitangent, direct light, scene and preview isolation. No legacy graph compiler fallback masquerading as MaterialX execution.
