# Stage 04.E.5 — Optimization & Integration QA

Prerequisite: approved E4 frontend and E2 native bridge, including the E1 RPC test fix. This patch changes only the Electron frontend and tests. No C++ ABI, GPU pipeline, npm manifest, lockfile or approved visual palette changes. Native version remains `0.1.0-editor.e2`, UI reports `Editor E5`.

## Fixes
- The title bar previously defined a drag rectangle across the dropdown's first row. Only the logo and empty title strip now allow native dragging; all menus and menu descendants have explicit `app-region: no-drag` and `-webkit-app-region: no-drag`. Both drag areas are suspended whenever a menu, context menu or modal is open. This is a source-level fix for Electron non-client hit testing; actual Windows mouse interaction must still be confirmed.
- Menu items support arrow navigation, Home/End, Enter and Escape; clicking outside closes the menu. The existing menu action set is retained.
- Outliner/Details visibility, statistics, thumbnail size, shader wrapping and log following persist separately in `stratum.preferences.e5`. Existing `stratum.workspace.e3` layout remains readable and unchanged. Reset Layout restores visible panels, stats and default tile size, plus the existing layout defaults; shader wrap and log follow preferences remain user choices.
- Avoid repeated orientation React state updates when yaw/pitch do not change. Poll less often while hidden, paused or failed; keep the same frame budget, camera math and one-in-flight policy. Skip overlapping status/log requests, identical log updates, and duplicate connect commands. No FPS or memory improvement is claimed without Windows measurements.

## Verification (PowerShell)
From the Electron directory after replacing files, use `npm test`, `npm run typecheck`, `npm run build`. Expected unit test count: 20. No npm install or C++ rebuild is necessary for the patch itself.

Run the real GPU tests with the existing bridge:
```
node .\tests\native-live.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
node .\tests\native-soak.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
```
The soak test is opt-in and starts 3 native processes in succession, checks 120 frames at varying sizes, camera and modes, concurrently queries status, and checks clean exit codes. These are real Windows GPU checks; do not use mock results as proof of native performance.

Run `npm run dev` and verify with the actual mouse: first item in File, View, Window, Tools, Help highlights and executes. In particular Window → Hide Outliner, Window → Show Outliner; also hide/show Details, hide both then restart and restore using Window or Reset Layout. Verify drag by empty title strip only, window controls, keyboard arrows, Escape, scale 100% and 140%, camera, pause/resume, focus and shader inspection. Close the dev editor, then run `npm start` to verify the built app. Check the native engine regression suite from the root with `cmake --build --preset windows-release` and `ctest --preset windows-release --output-on-failure`; normal incremental build, not clean-first.

## Local validation
20/20 Node tests pass using globally available TypeScript. Strict typecheck of the preference module passes. React source transpiles, and Chromium with React 18 plus a fixture bridge passed first-row clicks/hover for all five menus, keyboard navigation, outside dismissal, persisted panel visibility across a simulated fresh page, layout reset, frame requests/pause/resume and hit testing at 1024x650 with 140% scaling. The fixture does not reproduce native Electron drag handling or GPU timings. Full React 19 typecheck, actual Electron launch, CTest and GPU soak remain pending on Windows. No zero-copy path or floating docking is added by this patch.
