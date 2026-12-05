# Stage 10.1.07 — Render pipeline

## Contracts and frame ordering

The `stratum.renderer` v1 ABI is unchanged. `stratum.renderer.pipeline` v1 is an independent service (`render_pipeline.h`) with `configure` and `info`. Configure is valid only outside a frame; the native bridge scopes the settings to one render call and restores Off / EV 0 for previews. The production HWND path still never reads a full frame into RAM or transfers its pixels to Electron.

1. Begin: clear linear RGBA16F and D24S8; render existing opaque scene, including Brush/CSG, with depth and culling. Existing diagnostic lines and procedural world grid are rendered with their established depth rules. The grid is currently before resolve; FXAA/exposure also affect it.
2. Optional MSAA: render to matching RGBA16F/D24S8 multisample renderbuffers; resolve color and depth at identical dimensions with `glBlitNamedFramebuffer` and `GL_NEAREST`. Stencil is not consumed downstream. No integer picking buffer is averaged.
3. Resolve shader reads HDR and writes a separate `GL_SRGB8_ALPHA8` texture. Reference mapping is `clamp(linear * exp2(EV), 0, 1)`. This is not filmic tone mapping. Non-finite NaN color is replaced with zero; alpha is preserved within [0,1]. Optional FXAA-style edge filter uses perceptual luma for detection and linear color samples. No global blur. `GL_FRAMEBUFFER_SRGB` performs LDR encoding.
4. Present shader samples the sRGB texture (hardware decode) and either enables `GL_FRAMEBUFFER_SRGB` for an sRGB window or explicitly encodes for a linear window; never both. Existing UI texture view and diagnostic RGBA8 readback retain their display-encoded contracts. No image feedback loop.
5. Existing native HUD/gizmos/selection screen-space overlay is submitted at native window resolution after presentation, before swap; it is not passed through AA or exposure. OpenGL context remains on its existing owner thread.

Shadow, new sky, transparent-material sorting and filmic/physical lighting are future work; not advertised as implemented. Existing lighting shader deliberately unchanged for reference tests. Correct inverse-transpose normal handling, unit normals, front-face correction for mirrored models and singular lit-transform rejection remain in place. Existing cube, plane, sphere and Brush regression checks are retained. No new CSG algorithm or geometry representation.

## AA and memory policy

Editor default FXAA, legacy renderer default Off. Options Off / FXAA / MSAA 2x / MSAA 4x. Query supported sample counts of both renderbuffer formats and GL_MAX_SAMPLES. A request may use the next smaller supported sample count (or FXAA) if unavailable or beyond the target budget. UI reports requested versus actual AA. New allocations are checked for completeness; actual failed GPU allocation reports an error rather than pretending success. A failed MSAA replacement leaves the prior resources intact. Base resize creates a complete candidate before replacing the previous target. AA resources are allocated on first use / change and released on disable; no per-frame allocations for stable dimensions and mode. Base estimated attachment storage is 16 bytes/pixel; MSAA adds 12 bytes/pixel/sample. Per-target budget is 256 MiB, not an estimate of overall VRAM; transient resize can briefly hold two targets. At 3840x2160, MSAA 2x and 4x exceed this budget. Reduce render scale to use MSAA if needed. FXAA affects scene and current grid, not native overlay or React controls.

## UI / protocol

Viewport Settings contains Anti-aliasing, Exposure (-4..4 EV; editor Lit only) and actual AA indication. Local preferences migrate without discarding old camera settings. IPC validates options; native render diagnostic `pipeline` reports `sceneColor`, `displayColor`, `requestedAA`, `activeAA`, `samples`, `exposureEV`. Bridge version `0.1.0-editor.hwnd.5`. No new dependencies. Use Build-And-Run.ps1; existing native-hwnd test now verifies pipeline setting propagation; RenderLab GPU smoke checks reference HDR colors, edge changes, depth, resource accounting and release. Existing native-grid checks remain Off/EV 0 by default for deterministic comparisons.

## Validation

Linux Mesa llvmpipe OpenGL 4.5, EGL adapter (only platform asset path/proc loading adapted): actual Device begin/draw/end/read, HDR exposure (>1), sRGB 0.25 -> 137, FXAA, MSAA4, MSAA2 fallback, depth, resize, teardown. Portable Renderer geometry/descriptors and four Brush test cases. Node 48/48. Windows MSVC, React 19 full typecheck, native HWND composition and hardware performance require user verification. Do not treat software GPU timings as GTX 1050 Ti performance. Lighting, shadows, final tone mapping and later overlays not part of this patch.

## References
- https://wikis.khronos.org/opengl/Framebuffer
- https://wikis.khronos.org/opengl/GLAPI/glGetInternalformat
- https://docs.gl/gl4/glBlitFramebuffer

## Stage 10.1.09 — Infinite Grid & independent snapping

Both native backends use the same GLSL grid policy (the Node suite checks the
marked shared body for exact equality). OpenGL unprojects clip Z=-1/+1; Vulkan
uses corrected clip Z=0/+1 and inverted Y. The fullscreen triangle is an editor
pass, not level geometry; it is disabled by Show scene grid. Perspective and
free orthographic views use XY; Top/Bottom use XY, Front/Back YZ, Left/Right XZ.
The intersection with the world-origin plane is computed before derivatives;
invalid, out-of-frustum and nearly parallel rays are discarded after derivatives.

LOD targets a 24-output-pixel interval. Neighboring 1/2/5 decade levels are
cross-faded logarithmically, with major lines every ten intervals. The chosen
Display grid minimum is a lower bound, never an absolute snapping constraint;
far views automatically coarsen. The default is 1 cm; available display minima
are 1, 5, 10, 25, 50, 100, 250, 500, 1000, 2500 and 5000 cm. Undersampled
line directions are independently faded. The neutral minor lines are about one
physical output pixel wide; major lines and muted axes are slightly wider.
Analytic pixel coverage is weighted by scene/output extent, so reduced render
scale does not simply double the nominal thickness. Upsampling, FXAA, MSAA,
exposure and the monitor DPI may still affect the final visual appearance.
Perspective far-plane and grazing-angle fades remove noisy horizon lines.

The grid keeps its established depth-test / alpha-blend / no-depth-write rules,
including a small positive normalized-depth bias (opaque coplanar surfaces win).
It remains inside the scene pass before HDR resolve and postprocessing. No extra
framebuffer readback, render target, mesh, or HTML overlay is introduced.

`StratumEditorGridDesc` remains the 16-byte v1 descriptor. The optional
`StratumEditorGridDisplayDesc` embeds it as the first member, with base.size=20
and render_scale in [0.001,1]. Updated consumers accept either size, including
old callers. The service/function-table versions and old prefix are unchanged;
new RenderDemo must be deployed together with the updated Renderer/Provider
(old binary consumers reject the extended size). Vulkan's lighting UBO appends
one vec4 at offset 432; earlier offsets remain unchanged. SPIR-V grid filename
is versioned, and the build always regenerates shaders. The build script refreshes
native input timestamps once per content hash revision, preserving incremental builds.

The existing toolbar Snap control and translation interval are independent of
Display grid minimum in Viewport Settings. Translation snap retains its 50 cm
initial value, disabled by default, with steps 1–1000 cm (including 250). The
existing transaction-relative quantization is unchanged: round(total delta / step)
* step from the operation's initial position; it does not align an off-grid
origin at drag start. Rotation and scale snap rules are unchanged. Brush input
uses the translation snap step; manual Details remains unsnapped. Both preferences
are saved in editor-local storage (`stratum.grid.v1`), re-applied when connecting
to the native World, and not serialized into the game level. A dedicated Game
View control is not added here.

QA: `renderer.grid_policy` validates descriptor compatibility, render ratios,
LOD bounds and continuity, and line energy over subpixel phases; World and
shared-provider tests verify display minimum changes do not dirty the level or
change snap transactions. `native-grid` checks all six axial directions, pan,
distant view, zoom, visual minimum, actual pixel density, occlusion and coplanar
floor. The existing Vulkan native preview and HWND checks remain enabled.
`native-grid` logs paired whole-frame GPU medians with grid on/off when available;
this is not an isolated pass timer. Native Windows GPU and high-DPI visual QA
are still required. Linux Mesa GLSL pixel checks are not Vulkan execution.

## Stage 10.1.14 — diagnostic view modes

The existing mode enum is extended without renumbering Lit/Unlit/Wireframe. Normals and Depth are real scene-shader branches in OpenGL and Vulkan. Normals map normalized world-space normals to linear RGB using `n * 0.5 + 0.5`; Depth is linear view-axis depth in the editor clip range (5–8500 cm perspective via reciprocal fragment W, 5–7000 cm orthographic via window depth). Preview shadows/sky and exposure are disabled in diagnostic modes. Existing postprocessing encodes the result for display. Custom legacy shader programs are not required to interpret the new modes; the editor uses the built-in scene material. Game View suppresses editor grid/overlays independently of lighting. See `STAGE_10_1_14.md` for scope and QA.

## Final regression (10.1.15)

No shader or GPU ABI change. The new fixture exercises existing mesh/Brush/CSG geometry and five shading modes. The diagnostic OpenGL tool writes actual framebuffer BMPs, and HWND tests capture the desktop; these are distinct paths. Benchmark reports distinguish CPU submission, GPU timestamp samples, swaps, diagnostic readback and RPC. Final Windows results are pending; see `VIEWPORT_BENCHMARKS.md` and `STAGE_10_1_15.md`.
