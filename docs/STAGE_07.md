# Stage 07 — Entity & Component System

`StratumWorld` owns editor entities and components and exposes the versioned `stratum.world` v1 service. Core and Renderer retain their prior service tables. The viewport adapter collects typed draw instances from World; the legacy diagnostic path still draws the historic scene when no world is open. One mesh per primitive is reused by every instance.

A level has stable monotonically issued entity IDs, independent runtime handles tagged by the level generation, and UUID identity. Native edits validate a candidate before committing. Local transforms use Stratum Math TRS with quaternion rotations. The hierarchy update walks from roots, detects cycles and caches world matrices. Reparent can preserve world space if the result remains representable as local TRS. Delete removes the full subtree. Active state inherits down the hierarchy. Component metadata is supplied by the native registry.

The schema-1 `.stratumscene` format contains UUID, title, next entity ID, persistent IDs, parent IDs, active flags, TRS and typed component properties. A Stage 05 project gets a blank `Maps/Untitled.stratumscene` the first time it opens with the new editor. The Electron main process confines scene paths to project Maps, checks existing contents, writes and flushes a same-directory temporary file before replacement and uses exclusive publication for new files. File menu actions provide New, Open, Save and Save As. Dirty changes prompt before changing or closing the world.

Release CTest 52/52 and Electron tests 40/40 passed with typecheck and Vite build. `native-world.cjs` verified GPU changes on create/delete, identical pixels after reload and rejection of stale handles. Local evidence is in `out/stage07-qa`.
