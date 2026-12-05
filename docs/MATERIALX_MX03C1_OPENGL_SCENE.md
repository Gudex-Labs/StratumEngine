# MX.03c.1 — Native MaterialX OpenGL Scene

Prerequisite: accepted MX.03b (Vulkan Preview). This incremental stage adds OpenGL Lit scene integration only. MaterialX 1.39.4 remains the shader generator; no legacy graph compiler is restored.

## Architecture
- `stratum.assets.materialx` v1 resolves a saved `.mtlx` by stable asset ID and generates a trusted report. The existing descriptor ABI and level format are unchanged.
- `stratum.graphics.materialx_scene` v1 explicitly advertises scene execution in the OpenGL backend. The Vulkan scene provider does not advertise this service.
- RenderDemo resolves linked materials, compiles generated vertex/fragment programs, binds independent imported textures and submits native MaterialX draws in the HDR scene pass. Primitive geometry includes tangent frames; planar Brush triangles derive their frames from final surface UVs, including handedness.
- A bounded 64-entry scene program cache protects entries used in the current frame. Material registry revisions invalidate the cache; texture-only revisions reuse successful programs and retry failed reports. Preview program cache remains separate. Compilation is synchronous.
- Missing or unsupported assets remain visibly diagnostic, with a bounded warning log. Existing descriptors retain their original path. Existing opaque shadow casting is preserved; receiving scene shadows in MaterialX is not implemented yet.

## Workflow
Switch the editor to OpenGL and Lit. Select an object, then right-click a `.mtlx` asset and choose Assign to Selected Entity. On Brush select a face and select its material in Surface, then Apply Surface. Stable IDs survive save/load and assignment undo/redo. Saving an asset or reimporting its texture does not modify level data. The graph editor remains intentionally absent; the native asset commands are used by automated tests.

## QA
Native Assets QA now tests actual scene pixels from three independent maps, material XML save, undo/redo, reload and linked Brush surfaces with unchanged UVs. JS regression checks stable ID assignment and rejects unsupported material reports. Local tests: 103 Node.js tests, three existing Vulkan CPU provider tests, C++ syntax and TSX transpilation, actual MaterialX/OpenGL execution using Mesa llvmpipe with a temporary platform adapter and test asset services. Windows MSVC, full TypeScript type checking and real GPU/desktop QA must be run by the user.

## Scope restrictions
Opaque Standard Surface, OpenGL Lit only. No IBL, transparent material execution, scene shadow receiving, new graph editor or imported arbitrary mesh tangent generation. Diagnostic render modes use the existing geometry path. Vulkan scene links display a diagnostic material; Vulkan MaterialX Preview remains supported. The cache is not a disk cache or per-asset semantic cache: any material registry revision can rebuild programs. No new dependencies. Next: MX.03c.2 Vulkan Scene Integration.

## Build
`powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless`
