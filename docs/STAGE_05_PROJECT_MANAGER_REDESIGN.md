# Stage 05 — Project Manager UI refinement

Requires Stage 05 and Typecheck Hotfix 01. Replace only the included files.

- Project Manager starts at 1280×720 device-independent pixels, not maximized. Returning from a project restores this manager size. Windows may constrain the actual size on small displays.
- The existing editor starts at its previous default 1440×900 and remembers its normal bounds and maximized state within the current process. The same window-control React component is used by both screens. Engine bridge unchanged.
- Recent project thumbnail grid, search, refresh, details, double-click/Open, Browse and remove-from-history remain functional. Thumbnail artwork is an original generic illustration, not a captured project image.
- New Project screen has Games / Blank, fixed actual engine defaults, optional description, project location and name. Choose the parent directory through the native dialog, then Create. Only the main-process-selected path is used; the existing exclusive creation and manifest validation remain intact. There are no simulated templates or unavailable renderer settings.
- Inspiration: modern UE5 project hub and project creation workflow, not Epic code, branding, or assets. References: https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-7-release-notes and https://dev.epicgames.com/documentation/unreal-engine/creating-a-new-project-in-unreal-engine

## Verify (PowerShell)

From `D:\Gudex\Gudex Labs\StratumEngine\UI\Electron`:

```powershell
npm test
npm run typecheck
npm run build
npm run dev
```

Expected: 33 Node tests; no native rebuild required. Verify normal manager bounds at launch, title-bar controls, native directory chooser and cancel, creation of two different projects, settings persistence, open/close, and editor dimensions when reopened (normal and maximized). Test at 100% and Windows display scaling. Existing project data and bridge E2 are unchanged. Native Electron behavior and full React 19 typecheck require verification on Windows. UI was exercised in Chromium using local React 18 with mock IPC; window sizing was unit-tested using a mock BrowserWindow.
