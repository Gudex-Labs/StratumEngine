# Stratum Editor — 04.E.1 Electron Foundation / Native Bridge

Target: Windows x64, VS 2022 v143, OpenGL 4.5, Node.js 22.13+ (22 LTS recommended). Work in the project directory. Extract this ZIP into the project root, merging directories and replacing the three integration files. Do not delete UI/Editor or UI/Foundation; old StratumEditor.exe remains the diagnostic fallback. No Git commit/push is performed. No engine modules or Core source files are replaced.

## Build / run

From the root:

```powershell
cmake --preset windows-msvc -DSTRATUM_RENDER_GPU_TESTS=ON
cmake --build --preset bridge-release
.\out\windows-msvc\bin\Release\StratumEditorBridge.exe --version
ctest --preset windows-release -R '^electron\.bridge_native$' --output-on-failure --no-tests=error
Set-Location .\UI\Electron
npm install --no-audit --no-fund
npm test
npm run typecheck
npm run build
npm run dev
```

Check exit status at each step. Expected bridge version `0.1.0-editor.e1`. For local production bundle `npm start` after `npm run build`. `npm run dev` starts Vite on 127.0.0.1:5176 and launches Electron (Ctrl+C or closing the window stops development server). If port is occupied, Vite fails rather than silently changing the port. C++ code changes: close Electron, rebuild `bridge-release`, restart. UI-only changes: Vite HMR; no C++ rebuild. `STRATUM_NATIVE_CONFIG=Debug` selects the debug native executable. npm creates package-lock.json locally; retain it, review it and commit it with source. Subsequent dependency installs use `npm ci`. A complete transitive license/security audit and distribution notices are required before release, not claimed here.

## Native contract (protocol 1)

One child process per Electron main process. Child loads editor-profile modules using the existing ModuleManager and creates the existing hidden SDL OpenGL context. It emits `STRATUM_RPC {"id":0,"ok":true,"result":...}` at startup. Main sends newline-delimited JSON containing `id`, `method`, `params`. Other stdout/stderr lines are real logs. Native calls are on the owning C++ main thread. IDs match each request. Supported methods: status, objects, shaders, shader (four allowlisted filenames), capture (lit/unlit/wireframe, perspective/orthographic), shutdown. Native info and objects originate from the real renderer and demo inspection contracts. Capture: fixed 800x450 native offscreen frame, RGBA8 base64 with rows flipped to top-left. Canvas2D displays it; **not a continuous stream, not zero-copy, not a camera controller**. Snapshot after startup or explicit capture/shading/projection change. The bridge intentionally does not tick or simulate a game world; 04.E.2 will implement frame lifecycle/continuous viewport and input. Existing native editor remains unchanged. Renderer and demo resources released by existing module shutdown.

Electron main verifies top-level IPC sender, restricts methods/params, denies new windows and foreign navigation, uses sandbox and context isolation, limits pending requests, response sizes, timeouts, and shutdown. Development serves only loopback; production uses local bundle. Clipboard exposed only as bounded text operation. No arbitrary process, network or file operation exposed. Current security choices are development baseline, not full release audit.

## Workspace

Frameless desktop chrome, custom menus/toolbar/status, resizeable viewport/right column/bottom pane, object tree from engine, selection + actual read-only transform values, searchable shader assets, source inspector, real logs, command palette Ctrl+K, Content Drawer Ctrl+Space, scale selection. No fake Play/Add/Build commands. Layout currently session-local, not full docking; future 04.E.4 covers complete parity and persistence. No modifications to GPU module interfaces or ImGui code. Project discovery fixture no longer copies UI into headless isolated fixture because Electron node_modules would otherwise be copied; headless configuration never enters UI subdirectories.

## Acceptance

- Existing 47 tests remain registered (GPU option ON), plus electron.bridge_native. Build old targets as usual to verify the full set with `cmake --build --preset windows-release` and `ctest --preset windows-release --output-on-failure`.
- Native bridge test performs handshake, scene objects, GPU capture, rejection of unsupported command and shutdown, checks readback length and draw/error counters. Node tests exercise transport with a synthetic child, not the GPU.
- npm tests/typecheck/build; launch Electron; real GPU name, 6 demo objects and 4 built-in shader files; capture lit/unlit/wireframe and ortho; close app, verify bridge not left running; confirm Ctrl+K, resizing, details and shader source.
- Measure startup/RAM locally; do not invent results. Reconnect after stopping bridge, verify errors visible. HMR UI change without native rebuild. Attach screenshot of entire window.

## Dependencies

Electron 45.6.0 (MIT, Chromium/Node and their upstream notices apply), React and React DOM 19.2.6 (MIT), Vite 7.3.8 (MIT), React plugin 5.2.0 (MIT), TypeScript 5.9.3 (Apache-2.0), React types (MIT). Direct versions fixed in package.json; no external icon library is needed (own SVG icons). Electron release source: https://releases.electronjs.org/ . Electron security: https://www.electronjs.org/docs/latest/tutorial/security . Direct versions fixed but registry was unavailable during patch preparation, so lockfile and full dependency tree verification must be performed locally. Do not present this as a distributable production build.

## Verification performed in preparation environment

C++ syntax with GCC C++20 and -Wall -Wextra -Werror against actual repository contracts and pinned json.hpp (Windows ABI annotations stubbed for syntax only); TSX syntax transpilation with installed TypeScript, not full React typecheck; Node transport tests 2/2; Node syntax checks; CMake smoke parser exercised against synthetic fixture, not a real GPU result. Windows compilation, npm installation, Electron launch, GPU/visual verification remain local acceptance tasks.
