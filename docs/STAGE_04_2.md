# Stage 04.2 — Professional UI & Widgets (0.1.0-editor.2)

Manual overlay for the approved Stage 04.1 UI Refinement. Copy all archive entries into the project root, replacing existing files. No installer. Core, Math, SDL and Renderer sources unchanged. No dependency added.

## Incremental workflow

Close editor before linking. Keep `out/windows-msvc` and `.deps/cache`. Configure once after this patch:

```powershell
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
cmake --build --preset windows-release
ctest --preset windows-release --output-on-failure
```

For normal editor changes use `cmake --build --preset editor-release`, then `scripts/run-editor.ps1 -Configuration Release`. `editor-debug` is equivalent for Debug. These build only the editor target and dependencies in the same existing build tree. MSBuild uses incremental compilation; do not use `--fresh` or `--clean-first` routinely. A build target still rebuilds affected dependencies, may copy shaders, and relinks the executable when required. This is not live DLL hot reload or a cross-build compiler cache. Full suite requires `windows-release` / `windows-debug` targets. If dependencies or configuration change, rerun configure. A newly extracted file with older timestamp may be missed by MSBuild: if symptoms occur, update LastWriteTime of the changed sources only (or use clean-first as recovery). Do not delete the build/cache for routine edits.

## UI

Ctrl+K opens searchable command palette. Up/Down, Enter, Esc and mouse operate real commands. Ctrl+Shift+S saves layout. Shader Inspector: select a shader, Inspect shader or double click, view actual local source, reload/copy/wrap. Context menu copies filename. Browser tile scale. Details copies the actual selected model matrix. Output Log copies filtered activity and supports auto-scroll. All scene data remains read-only until entity stages. No editor changes to shaders. Existing layout retained.

## QA

New non-GPU test `editor.widgets` validates command model filtering, IDs, path guards, newline normalization. Existing GPU smoke remains registered when enabled. Expected 47 tests with GPU enabled. Manual: open palette, type viewport wireframe, Enter, observe mode; reset to Lit; open shader from browser and compare source, reload/copy/wrap; copy transform and log, check tile size; dock and restart. Run normal editor build twice, note what recompiles and elapsed time; do not infer cache speedup without measurements. Windows compilation and runtime must be verified locally.
