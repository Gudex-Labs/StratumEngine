# Viewport benchmark protocol (10.1.15)

No new GPU results were measured in the patch preparation environment. Use `Build-And-Run.ps1 -FinalQA` on the target Windows PC. Results are generated, not shipped as fabricated samples.

| Series | Historical 10.1.01 | 10.1.15 |
|---|---:|---|
| Offscreen CPU submit p50/p95 ms | 0.563 / 0.924 | pending |
| Offscreen readback + flip p50/p95 ms | 1.692 / 2.604 | pending |
| Offscreen GPU p50/p95 ms | 0.052 / 0.089 | pending |
| Offscreen RPC p50/p95 ms | 7.012 / 9.606 | pending |
| Offscreen sequential frames/s | 137.67 | pending |
| Native OpenGL and Vulkan Low/Medium/High | not comparable | pending |

Historical figures are from `STAGE_10_1_BASELINE.md`, not this run. Baseline replay loads unchanged Brush Workshop, 960×540, eye (-610,-670,435), target (0,0,55), FOV 51, grid on, shadows/preview lighting off, AA off, 120 warmup + 600 measured diagnostic RGBA frames; compare geometry counts and note changed pipeline before interpreting differences. Outputs: `offscreen/baseline-samples.json`, `summary.json`, BMPs of real diagnostic frames and roundtrip scene. CPU roundtrip includes submit/readback/pipe/parsing; it is not native display latency. Historical test `native-viewport-baseline.cjs` preserves old reproduction of known bug (picking removed CSG) and is not replayed as a current expected-pass regression; its old expectation is intentionally not reused. Existing current picking tests cover evaluated CSG.

Native soak: real Win32 child, per API three independent processes, each preset 120 initial swaps excluded + 1000 recorded, 60 cap, VSync off, same validation scene, focus all, Game View on to avoid selection/HUD overhead and grid off. Physical target drawable approximately 960×540 where desktop allows; actual drawable/render extent, DPI, active AA and camera recorded. Low scales target to 75%, so that series is not an equal-resolution comparison. Compare presets and APIs at matching conditions; not directly comparable to historical offscreen transport. `soak-OpenGL` / `soak-Vulkan` JSON raw samples and summaries. Verify sequence, zero reported framebuffer read bytes, error count, geometry and resource counters. GPU p50/p95 from unique tags where provided, otherwise reported values (may be delayed/repeated). Native swap cadence is not compositor/display FPS. Input-to-photon, actual VRAM, compositor dropped frames and independent transfer time remain N/A; storage counter is renderer accounting, Vulkan an estimate. No 60-FPS guarantee. Inspect memory/resource trend, not an automatic proof of zero leaks.
