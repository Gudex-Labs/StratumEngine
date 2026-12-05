# Stage 10.1 — Professional Viewport & Rendering Overhaul

Status: accepted by the author on 2026-12-04 after Hotfix 04. Stage 10.1 is closed. Stage 11 is authorized to proceed under the original roadmap, but its exact scope must be recovered before code changes. See [final acceptance](STAGE_10_1_15.md).

## Current architecture

Production: Electron/React controls and IPC, native C++ World and NativeViewport, Win32 child HWND with OpenGL 4.5 or Vulkan. World, camera, mesh/CSG, selection and transactions remain native. No full viewport RGBA CPU readback in the normal presentation loop. The dedicated OpenGL diagnostic binary intentionally reads RGBA, and thumbnail generation uses a separate path. No claim of zero total copies or compositor-level latency.

OpenGL remains the default for first launch; Vulkan is selectable via Graphics API Settings and restarts the native session. Startup failure can fall back to OpenGL with a warning; no silent in-session failover. Direct3D not supported. Legacy binary transport and original HWND prototype are historical, not supported production paths. See [PRESENTATION_BACKENDS](PRESENTATION_BACKENDS.md), [VIEWPORT_ARCHITECTURE](VIEWPORT_ARCHITECTURE.md), [RENDER_PIPELINE](RENDER_PIPELINE.md), [EDITOR_CAMERA](EDITOR_CAMERA.md), [EDITOR_GIZMOS](EDITOR_GIZMOS.md).

## Integration

[Final QA procedure and limitations](STAGE_10_1_15.md), [benchmark methodology](VIEWPORT_BENCHMARKS.md), [progress](STAGE_10_1_PROGRESS.md). The final regression builds both APIs, exercises historical tests and a separate ViewportValidation fixture, and launches a disposable copy in an isolated Electron profile. No new dependencies, public C ABI changes, production graphics features, or scene schema changes in 10.1.15. The only normal-editor functional fix is retaining saved shading mode on connect/reload.
