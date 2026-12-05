# Native viewport toolbar (10.1.14)

Electron controls send validated settings through `hwndConfigure`; the native viewport controller and its OpenGL or Vulkan presentation backend remain authoritative. The shared controller composes overlay geometry after the camera update and before the matching swap. Camera orientation axes derive from its real camera right/up basis. The current configuration and frame counters identify the presented camera snapshot. No additional frame request loop or framebuffer copy is introduced by the toolbar.

## Keys

| Key | Action |
|---|---|
| Q / W / E / R | Select / Translate / Rotate / Scale when not navigating with a captured mouse |
| RMB + WASD / QE | Fly camera |
| RMB + wheel | Fly speed |
| F | Focus selection |
| G | Toggle Game View with viewport focus |
| Escape | Cancel a native transaction or exit popup/maximized view |
| Ctrl+Z / Ctrl+Y | Undo / redo |

Game View temporarily suppresses grid and native editor helpers, including selection contours, axis indicator, stats and gizmo. Selection and editor preferences remain; hidden left-click tools are disabled. Popup and modal occlusion rules stay in effect. The toolbar wraps on narrow widths. See `STAGE_10_1_14.md` for limitations and acceptance steps.

## Final regression

`Build-And-Run.ps1 -FinalQA` runs prior tests plus dedicated validation and real production UI tests, using only disposable copies of `examples/ViewportValidation`. Isolated Electron `userData` under `out/qa` is selected before the single-instance lock; the normal profile is unaffected. Saved shading mode survives connect/reload; camera starts in Perspective as before. The native rendering loop is unchanged in 10.1.15. See `STAGE_10_1_15.md` and `VIEWPORT_BENCHMARKS.md`.
