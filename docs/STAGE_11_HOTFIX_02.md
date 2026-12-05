# Stage 11 — Material Drag & Drop / Viewport recovery (Hotfix 02)

Apply to Stage 11 Material System + HWND Outline QA Hotfix 01. Replace only the files in this archive. Keep all existing source, projects, and settings. No new build script, no CMake cache reset; the existing `Build-And-Run.ps1` is unchanged.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless
```

## Material drag

- The content browser uses the existing per-drag opaque token and native OLE target for material assets. Main resolves the asset from the native registry before arming; untrusted descriptors in renderer parameters are ignored. Geometry drops retain their instantiate path. The Details panel also accepts materials on a Mesh Renderer.
- Native picking uses the actual rendered camera and surface extent. Only visible, enabled meshes are eligible; empty space, brush-only entities, modal/popup and Game View reject a material drop. A late arm after DragEnter is retried in DragOver. Unauthorized data never changes World.
- A render-only World override feeds the existing mesh draw tint and preview material service, shared by GL and Vulkan. Vulkan invalidates its cached batch when the hover changes. No edit, revision, dirty flag, selection or Undo entry is created by hover. Leave, cancel or timeout restores the original material. A completed drop retains preview up to two seconds until main finishes the existing `Assets.action('assign')` transaction. Target ID is recorded at release; no re-picking after the camera changes. Brush surfaces, external textures and UV editing remain Stage 12.

## Viewport recovery

- Native focus/capture cancellation invalidates old queued input without clearing selection. Fresh input remains usable. The child checks overlapping visible siblings and repairs its z-order only if needed, without activating the window or altering popup clipping. Parent focus/restore and renderer visibility/focus/pageshow trigger a current configuration. Native suspension is reported explicitly and the renderer retries after it becomes visible. Never replay a cached hidden rectangle on restore. No new graphics API restart.
- The suspected HWND z-order/suspend race is addressed, but the original failure was not reproduced on actual Windows here. Manual verification on both backends remains mandatory.

## Regression tests

- 78/78 Node tests passed locally; existing graphics IPC test now verifies resolved material, target assignment, one-shot token, invalid target, completion acknowledgment, and unchanged primitive instantiation.
- 12/12 World model tests (including gallery) passed with a portable C++20 compiler; `world.material_hover` added to CTest. Tests verify draw override, no change to saved data, cancellation, reassignment, undo/redo and scene generation.
- Viewport policy and idle/controller tests passed locally; the latter checks selection and the next click after cancellation.
- Direct OLE callback policy checked with mocked Win32/OLE calls locally; this is not an actual Windows drag session. TSX syntax/transpile and JS syntax checked, not full typecheck or MSVC build.
- Existing native-assets test now requires actual OpenGL pixel change before assignment, unchanged World/export state and restored pixels on cancel. Existing native-hwnd tests require a new frame and both original outlines after real minimize/restore. These GPU/Windows tests are not run in this environment.

## Manual acceptance

On each graphics API: add two mesh primitives, create a conspicuous material, drag slowly across both meshes without releasing; original material must return when leaving each target. Drop on the second mesh, verify only that mesh changed and no new object appeared. One Undo/Redo must change the committed assignment. Cancel with Escape or drop on empty space; no edit. Verify Details/context-menu assignment, scene save/reopen, primitive drag. Select an entity, minimize/restore three times, switch to Outliner/Details/Content Browser, open/close a menu and a material dialog, click the viewport and use W/E/R, RMB/WASD and F without API restart. Preserve selection/camera on focus-only transitions. If lock persists, collect latest `native-hwnd.log`, `hwnd-result.json` and relevant `hwnd-result-restore-outline-*.png`; include graphics API and whether frame counter still advances.
