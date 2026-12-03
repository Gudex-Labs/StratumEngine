# Stage 04.E.2 — Live native viewport (0.1.0-editor.e2)

Baseline: approved Stage 04.E.1 Electron Foundation + RPC test hotfix and previous native Stage 04.2. Copy these files into the project root. No changes to Core, Math, PlatformSDL, Renderer, ImGui or npm dependencies. Only RenderDemo gains a separate additive camera service; old RenderDemo and inspector contracts remain unchanged. The old screenshot RPC remains supported for the legacy smoke test.

## Implementation boundary

The native bridge renders actual OpenGL frames with the existing GPU renderer and an explicit camera, reads the RGBA target into CPU memory, flips it to top-left, then sends one binary packet on stdout. Electron displays the bytes in Canvas2D. The browser does not render the 3D scene. This is **not zero-copy, shared GPU textures, PBO asynchronous readback, or full editor camera/scene editing**. Frame budget: 518,400 pixels, dimensions <=1280 x 960, with aspect preserved (e.g. 960 x 540 for 16:9). Default cap 24 FPS, selectable 15 / 24 / 30; actual performance must be measured on Windows. At 960x540 a raw frame is 2,073,600 bytes, ~49.8 MB/s at 24 frames/s, before internal copies. Only one live frame request is outstanding; the main process validates request sizes and camera. Hidden windows stop requesting frames; Pause stops continuous frames while permitting refresh, resize and camera changes. Viewport does not modify scene objects. The F key centers on selected object's origin, not its bounding box.

## Controls

Click viewport to focus. RMB drag orbit, MMB drag pan, wheel zoom, WASD/QE translate camera and orbit target, Shift increases translation speed, F center on selected object, R reset. Projection and shading retain existing dropdowns. Pause / Resume, Refresh, Reset camera, and FPS limit operate independently. FPS shown is measured displayed frame throughput (first sample may be zero until enough data); ms measures request through paint submission, not GPU time.

## Build and test (PowerShell, project root)

Close Electron and the old ImGui editor before copying/rebuilding. After copying only this patch, touch the changed C++ sources and header to invalidate MSBuild incremental timestamps:

```powershell
& {
  $ErrorActionPreference = 'Stop'
  foreach ($file in @('modules\RenderDemo\src\demo.cpp','modules\RenderDemo\include\stratum\render_demo_camera.h','UI\Electron\native\main.cpp')) {
    (Get-Item -LiteralPath $file).LastWriteTime = Get-Date
  }
  cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
  if ($LASTEXITCODE -ne 0) { throw 'Configure failed' }
  cmake --build --preset bridge-release
  if ($LASTEXITCODE -ne 0) { throw 'Bridge build failed' }
  $version = & .\out\windows-msvc\bin\Release\StratumEditorBridge.exe --version
  if ($LASTEXITCODE -ne 0 -or $version -ne '0.1.0-editor.e2') { throw "Old bridge: $version" }
  ctest --preset windows-release -R '^electron\.bridge_native$' --output-on-failure --no-tests=error
  if ($LASTEXITCODE -ne 0) { throw 'Native smoke failed' }
}
cd .\UI\Electron
npm test
npm run typecheck
npm run build
node .\tests\native-live.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
npm run dev
```

No new npm install or clean rebuild required. Preserve `node_modules`, package-lock.json, out, .deps. Run the native-live test with Electron closed. It checks live binary frames, geometry pixels, camera and mode changes, target resize, rejection of invalid camera/oversized extent, recovery and 30-frame bridge-only throughput. Existing snapshot CTest remains unchanged in purpose; version updated. Full regression: from project root `cmake --build --preset windows-release` then `ctest --preset windows-release --output-on-failure` (includes ImGui fallback tests).

## Local validation and remaining acceptance

- GCC C++20 syntax checks of native bridge and RenderDemo using existing project headers with MSVC ABI macros neutralized: PASS; Windows-specific branch not compiled here.
- Node 22 transport/camera tests (including E1 tests): 9/9 PASS.
- Node syntax and TypeScript transpilation: PASS. Full Electron dependency-backed typecheck, Vite build and Windows/OpenGL live test not executed in this environment.
- On Windows check actual FPS, frame pacing, resize, input focus, hidden/minimized behavior, modal overlays and old editor regression. Zero-copy integration remains a separate optimization to investigate after measuring.
