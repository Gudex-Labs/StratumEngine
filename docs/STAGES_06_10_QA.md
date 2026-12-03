# Stratum Engine Stage 06–10 QA

Verified locally on Windows x64 with Visual Studio 2022 v143, Node 22, Electron and native OpenGL 4.5 Core on NVIDIA GTX 1050 Ti.

| Stage | Status | Evidence |
| --- | --- | --- |
| 06 — Advanced Viewport | Verified | [Stage 06](STAGE_06.md), originally 48 CTest and 38 Electron tests, native viewport/soak/performance |
| 07 — Entity & Component System | Implemented and verified | [Stage 07](STAGE_07.md), 52 CTest, native World and level validation |
| 08 — Outliner & Details | Implemented and verified | [Stage 08](STAGE_08.md), 53 CTest, picking, gizmos, atomic edits and history |
| 09 — Content Browser | Implemented and verified | [Stage 09](STAGE_09.md), native registry, confined file operations and GPU thumbnails |
| 10 — Brushes & CSG | Implemented and verified | [Stage 10](STAGE_10.md), 57 CTest, Brush Workshop and real editor |

Added C++ test cases total 9 (World 5, Brush 4) and added Node tests total 2 compared with the inspected Stage 06 baseline. Opt-in native bridge checks also cover real renderer output, documented timing measurements, asset scale, rotation and scale, and durable reopening.

New implementation modules are World, Assets and Brush. Updated modules include RenderDemo and the existing Electron native/desktop/renderer integration. Added test fixtures and the Brush Workshop example. Existing project work from Stages 04–06 was preserved in the local tree.

## Reproduce

```powershell
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
cmake --preset windows-headless
cmake --build out/windows-headless --config Release --parallel 4
ctest --test-dir out/windows-headless -C Release --output-on-failure

$bridge = (Resolve-Path out/windows-msvc/bin/Release/StratumEditorBridge.exe).Path
foreach ($test in 'live','viewport','soak','world','tools','assets','brush','levels') {
    node "UI/Electron/tests/native-$test.cjs" $bridge
}
node UI/Electron/tests/native-perf.cjs $bridge 30

Push-Location UI/Electron
npm test
npm run typecheck
npm run build
npm start
Pop-Location
```

The OpenGL context availability is exercised by GPU-labelled CTest and the opt-in native scripts. Raw machine-specific QA logs and captures remain under `out/stage06-qa` through `out/stage10-qa`.
