# Stage 04.E.4 — Feature Migration & Camera Controls

Requires accepted Stage 04.E.3 and the E2 native bridge. No C++ changes, no npm dependency changes. UI version E4, native protocol 1 and bridge version 0.1.0-editor.e2 unchanged.

## Camera

- RMB drag: free look around the current eye. Right/down mouse movement turns view right/down.
- Alt+LMB drag: orbit around the target (F selects the selected object's model translation as target).
- MMB drag: pan. Wheel: zoom. WASD/QE and Shift: move/accelerate. R: reset.
- Orthographic and perspective remain native. Free look preserves the eye; orbit preserves the target and distance. Focus is on the object origin, not bounding-box fitting. The displayed axes use the camera of the rendered frame.
- Existing distance, pitch, coordinate and resolution limits remain.

## Migrated features

- Window menu: hide/show Outliner and Details independently. Reset Layout restores both. View menu: toggle statistics. Viewport remains the principal panel.
- Command palette: multi-term case-insensitive search, Up/Down selection and Enter execution, additional render/projection/layout commands.
- Shader Inspector: Reload from disk, Wrap, Copy source. Read-only.
- Content Browser: thumbnail size control (75–140%), existing list/grid and context menu.
- Output Log: Follow toggle, existing search and copy.
- Ctrl+Shift+S and File > Save Workspace Layout: explicitly save existing workspace settings. No level write.
- E3 layout and scale storage remain compatible. Added transient panel visibility, wrap, thumbnail size, log-follow and statistics settings are session-only.

## Verification (Windows PowerShell)

```powershell
Set-Location 'D:\Gudex\Gudex Labs\StratumEngine\UI\Electron'
npm test
npm run typecheck
npm run build
node .\tests\native-live.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
npm run dev
```

Expected: 17 Node tests. Check E4 in the status bar. Use RMB over the viewport to look around without orbiting; press F on Checker Cube then Alt+LMB orbit. Check Q/E, WASD, MMB and wheel, both projections. Verify command palette arrow navigation, shader reload/wrap, log Follow, thumbnails, hide/show panels and reset. Verify no errors and all existing E3 features.

## Limits and verification scope

Local Node tests (17), strict typecheck of the pure camera/command modules, TSX transpilation and Chromium interactions using a React 18 test fixture passed. No Windows Electron or live OpenGL test was executed locally. Full React 19 typecheck and native test must be repeated on Windows. Full floating/detachable docking, independent Viewport closure, game world editing, play mode, direct GPU texture transfer and packaging are not included. The new controls do not simulate unsupported engine features. Old ImGui editor remains available as a diagnostic fallback.
