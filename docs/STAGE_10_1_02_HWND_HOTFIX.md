# Stage 10.1.02 — HWND production hardening (manual acceptance pending)

Baseline: user-supplied StratumEngine(1).zip, Codex HWND Revision. This patch retains the Windows x64 HWND-only production bridge. The old full-frame binary readback route is not restored. The offscreen diagnostic executable StratumEditorGpuTest remains separate. GPU thumbnails and diagnostic capture are not production frame transport.

## Changes

- The old 518400-pixel budget, 1280x960 extent caps and matching World editor-coordinate limits were inherited from the binary frame transport. Native presentation now computes the target from physical drawable size times Render Scale, with a 4096-pixel per-axis / 3840x2160 total pixel cap. The cap is a conservative memory policy for the current hardware, not a benchmark result. The diagnostic readback budget is unchanged. At UHD the current color and depth attachments occupy about 63.3 MiB, excluding driver overhead and other resources. Existing 50/75/100% settings are preserved. World picking, marquee, brush picking and gizmo input accept the larger viewport. No changes to the renderer's resource ABI, material or lighting model.
- The bounded input queue coalesces adjacent absolute motion or relative deltas without reordering press/release or key boundaries. Relative mode avoids duplicate WM_MOUSEMOVE samples. A full queue discards the ambiguous batch and delivers a cancellation; capture and relative state are released. `inputOverflows` is exposed in surface diagnostics.
- Opening a modal/popup, changing projection/tool/selection, resizing the drawable or changing render extent cancels active interactions and releases capture. While menus are open keyboard shortcuts and wheel actions cannot modify the scene. Ctrl shortcuts are blocked during a drag. The final release coordinates are applied before committing gizmo or marquee operations. This uses existing World transactions; it does not implement the future professional gizmo geometry.
- `native-hwnd.cjs` defaults to the production transparent BrowserWindow, asserts visible scene color variation, compares the desktop crop in Lit/Wireframe, checks native extent, zero pixel readback and input overflow counters. This is a smoke test, not exhaustive proof of compositor correctness. Opaque prototypes may still be tested with explicit `--opaque-root` / `--opaque-content` flags. No new Chromium flags are required.
- Native bridge and GPU test tool version: `0.1.0-editor.hwnd.2`. Handshake and diagnostic test expectations are updated together.

## Build / test (PowerShell, repository root)

```powershell
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
.\out\windows-msvc\bin\Release\StratumEditorBridge.exe --version
```

The full incremental preset builds the updated World module, bridge, GPU test tool and the new `electron.viewport_policy` CTest. Do not use --clean-first. Update LastWriteTime on the replaced C++ sources if archive timestamps are older than the existing object files.

```powershell
cd UI/Electron
npm test
npm run typecheck
npm run build
node .\tests\native-live.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorGpuTest.exe
node .\tests\native-viewport.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorGpuTest.exe
node .\tests\native-soak.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorGpuTest.exe
$env:STRATUM_HWND_TEST_LOG = Join-Path (Resolve-Path ..\..\out) 'hwnd-hotfix-test.json'
& .\node_modules\electron\dist\electron.exe .\tests\native-hwnd.cjs
Get-Content $env:STRATUM_HWND_TEST_LOG
Remove-Item Env:STRATUM_HWND_TEST_LOG
npm run dev
```

Run the HWND smoke test with an unobstructed desktop. It opens its own test window and captures its viewport region. The actual editor is launched afterward for manual acceptance.

## Local checks in the patch preparation environment

- Portable viewport extent and input queue C++20 test executable: PASS with GCC `-Wall -Wextra -Wpedantic -Werror`.
- `npm test`: 44/44 PASS.
- JS syntax checks for changed files: PASS.
- Windows MSVC, native GPU/desktop test, real DPI, OLE drag/drop, capture and new World editing test: not executed here. Full TS check not executed here because installed React/Electron dependencies are absent; only one UI help string changes.

## Manual acceptance

Open Brush Workshop at 100% render scale, resize/maximize, compare HUD framebuffer/display dimensions, click objects near all corners, select from Outliner, drag and release a gizmo, Ctrl+Z, open menus/Command Palette during an operation, switch focus via Alt+Tab and test camera and keys. Test 125/150% DPI if available, and drag/drop from Content Browser. Check no stale windows, flicker or stuck keys. Note FPS separately for 100%, 75% and 50%. Current quality settings and cap are preserved. No claim of a measured FPS improvement or flicker elimination is made here.

Do not progress beyond Stage 10.1.02 without user acceptance. After acceptance, skip Shared GPU Texture / backend selection as previously agreed and proceed to Stage 10.1.05 Professional Camera. The future lighting, grid and true 3D gizmos remain separate stages.
