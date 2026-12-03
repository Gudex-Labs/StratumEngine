# Stage 05 — Project Manager

Baseline: accepted Stage 04.E.5. The Electron main process owns project I/O; the renderer can only use allowlisted project operations through the existing sandboxed preload. No new dependencies, native bridge changes, or changes to the E5 workspace design. Engine protocol and version remain E2.

## Project format

Create via **New project**, enter a display name and optional description, then select an existing parent directory in the native directory dialog. The child directory must not exist. Example:

```
MyGame/
  MyGame.stratum
  Config/
  Content/
  Maps/
  Saved/
```

`.stratum` is UTF-8 JSON with `format: "StratumProject"`, `schemaVersion: 1`, `engineVersion: "0.1.0"`, `id` (UUID v4), `name`, `description`, `createdAt` and `updatedAt` (UTC ISO timestamps). Project path is discovered at open; it is not embedded in the manifest. Display name changes do not rename the directory or manifest. Existing directory names are never overwritten. Invalid schema, malformed JSON, oversized files (>64 KiB), reserved Windows names and missing manifests are rejected. Current compatible engine version is exactly 0.1.0; no migrations yet.

Recent history lives in Electron `app.getPath('userData')/recent-projects-v1.json`, up to 30 entries, most recent first. Removal deletes history only. A moved project can be opened through Browse; its old recent entry can be removed. Settings and history use same-directory temporary files and rename; no automatic project deletion. If history cannot be saved, the project still opens with a warning. No cloud or accounts.

## Usage

Startup opens Project Manager. Open or create a project to start the native bridge. Use File > Project Settings, Open Project Folder, Close Project. Closing unloads the workspace and requests native bridge shutdown; reopening starts a new native session. UI workspace preferences remain global (E5). Opening a project still shows the built-in Sandbox preview; scene serialization, loading project maps, importing assets and game export are later stages. Maps and Content are empty directories, not functioning scene/asset pipelines.

## Windows verification

From PowerShell:

```powershell
Set-Location 'D:\Gudex\Gudex Labs\StratumEngine\UI\Electron'
npm test
npm run typecheck
npm run build
node .\tests\native-live.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
node .\tests\native-soak.cjs ..\..\out\windows-msvc\bin\Release\StratumEditorBridge.exe
npm run dev
```

Expected 30 Node tests. No npm install or C++ rebuild is required if accepted E5 is installed. Create two projects in a disposable local folder; verify folder structure, duplicate rejection, Unicode name, settings save, close/reopen, restart history, native dialogs, canceled dialog, missing history entry, removal without file deletion, and all E5 viewport controls. In Task Manager confirm bridge process is absent on manager startup and after Close Project; reopen starts a new process. The unit tests use temporary real directories and do not access personal projects.

## Verification limitations

Local tests ran with Node on Linux, using real filesystem operations. React UI was transpiled and exercised in Chromium with React 18 and a mock preload/native bridge; full React 19 typecheck, Windows dialogs, Windows filesystem rename semantics, process shutdown and real GPU integration need local Windows confirmation. No runtime FPS claims, no direct GPU transport, no project map persistence.
