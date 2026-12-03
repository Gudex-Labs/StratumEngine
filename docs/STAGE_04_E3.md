# Stage 04.E.3 — Professional Editor Design

Requires accepted 04.E.2. Only Electron renderer-side files changed. The native bridge remains version 0.1.0-editor.e2; its protocol, OpenGL, input math, binary frame validation and frame-rate limits remain unchanged. Editor About/status identify E3. Existing package.json/lockfile remain unchanged (no new dependencies). No Unreal Engine code or assets are included.

- One viewport toolbar, real focus/reset/pause/FPS/shading/projection/maximize controls and camera orientation overlay, no simulated editing tools.
- Three resizable dividers (mouse or keyboard arrows), layout/scale/list-mode persisted and validated in localStorage. Storage is per Electron origin (dev/build can have separate preferences). Reset Layout restores defaults. Very small windows impose panel minimum sizes; scroll panels when necessary.
- Outliner world and scene-group expansion; case-insensitive search; selection updates read-only Details, real transform and material data; World Info uses bridge status. No editable scene entities, rotation property or components fabricated from unavailable data.
- Content Browser folder navigation, breadcrumbs, filter, list/grid, shader context menu and real inspector. The asset hierarchy is the existing Engine/Renderer/Shaders namespace, not a general filesystem or new asset system. Icons are procedural type icons, not rendered asset previews.
- Command palette autofocus and Enter executes first matching command; Ctrl+K opens, Ctrl+Space toggles drawer, Esc closes dialog/menu or maximized viewport. Output Log has case-insensitive filter and copy. No full drag-to-dock or detachable panels yet; this remains future integration scope.

## Windows verification

```powershell
Set-Location 'D:\Gudex\Gudex Labs\StratumEngine\UI\Electron'
npm test
npm run typecheck
npm run build
node .\tests\native-live.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
npm run dev
```

No npm install or native rebuild is required if the accepted E2 installation remains in place. Expected Node tests: 12 (9 existing + 3 workspace tests). Verify 100%, 115%, 125%, 140%; resize each splitter; close/reopen and reset; maximize viewport and restore; test all modes, camera and shader inspection. At minimum window size and large scale some panels require scrolling. Actual Windows/Electron performance and full project typecheck must be verified locally.

## Local verification

12/12 Node regression tests and strict TypeScript check of workspace.ts and camera.ts passed. TSX transpilation passed. Chromium test using locally available React 18 and a mock IPC bridge (not the pinned Electron/React 19 production runtime) exercised search/selection, Details category, World Info, shader dialog, Ctrl+K, keyboard resize/storage and Reset Layout. Visual checks at 1305x860 and 1024x650. No real GPU test executed in the Linux authoring environment. Preview uses a stored previous Stratum scene image and fixture data; it is not a native performance measurement. Preview and test harness are not shipped in patch.
