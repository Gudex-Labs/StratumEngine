# Stage 12.M.2b.2 — Native Vulkan Preview

## Scope

Stage 12.M.2b.1 (live material links and persisted workspace) was accepted with all 25 checks PASS and a score of 8/10. This patch completes the separate Vulkan-preview deliverable. Existing graphs, linked materials, workspace persistence, project files and main viewport behavior are preserved. No public C ABI is changed. No new third-party dependency is added.

## Native implementation

- `VulkanMaterialPreview` is a lazily allocated per-bridge material rendering context. It creates an independent `Gallery` / RenderDemo instance using the production Core texture service, and a separate Vulkan instance/device with a graphics queue. The offscreen path does not create a Win32 surface or enable the swapchain device extension.
- `Preview::initMaterial` / `materialFrame` reuse the existing Vulkan vertex format, albedo array and mip generation, clip-space correction, scene shaders, RGBA16F render pass, depth buffer, post-processing pipeline and FXAA. A dedicated R8G8B8A8_SRGB 384×384 color attachment is copied into a host-visible buffer after a fence. The copy is flipped to bottom-up RGBA for the existing 24-bit BMP encoder. No presentation or main viewport swapchain is involved. Camera-only changes reuse GPU geometry and albedo data; a changed material inventory rebuilds the texture/pipeline resources using the existing device path.
- Material view camera parameters and descriptor validation remain in RenderDemo. Camera-enabled imported textures now pass through `Gallery::materialView` with their stable asset ID, rather than dropping the texture reference. The independent preview observes asset revisions and never edits World.
- The Vulkan bridge answers `materialThumbnail` with actual Vulkan pixels, backend and dimensions; the ordinary OpenGL bridge continues to return 192×192 native pixels. Primitive thumbnails keep their previous protocol. Vulkan failure returns an error, not an OpenGL frame mislabeled as Vulkan.
- The material window main process validates the bounded canonical base64 and BMP signature, size, dimensions, pixel depth and encoding before returning the frame. The UI label uses returned metadata, never an assumed backend. Existing latest-only queue prevents unbounded preview requests. On close the material window requests idempotent native release; project/bridge shutdown also destroys the independent Vulkan resources.
- The existing `Build-And-Run.ps1` content-hash refresh group tracks the new header. No additional build scripts.

## Limits

This is a real native Vulkan offscreen render, not a Vulkan HWND child, zero-copy shared image, direct GPU compositing, or a general Vulkan implementation of Graphics v1. Only the material preview uses CPU readback and bitmap IPC; the main viewport still uses normal direct native presentation. The bridge processes preview requests synchronously, so readback and first pipeline allocation may transiently affect responsiveness. No cross-backend pixel equivalence or specific frame rate is claimed. Preview is 384×384 on Vulkan and 192×192 on OpenGL. Material semantics remain the accepted albedo graph subset; arbitrary shader generation, PBR, advanced shading models and arbitrary dock/floating panels are not implemented in this patch.

## Local validation

- 94/94 Node tests PASS, including exact backend/size/BMP validation and release on material window close.
- Rebuilt three portable C++ provider test executables: provider_scene, editor_integration, shared_world all PASS. Shared World test uses an independent preview Gallery, verifies imported texture bytes, UV selection, camera matrices, texture revision invalidation, missing fallback and unchanged serialized scene.
- C++ syntax check of new native Vulkan preview header and existing Preview implementation using the bundled SDL Vulkan headers plus minimal Win32/test-surface shims PASS. This is not a Windows build and does not execute GPU commands.
- TSX transpilation and JS syntax PASS. Full TypeScript typecheck, MSVC, real Electron window, physical Vulkan and OpenGL GPU acceptance not executed locally.

## Windows acceptance

Install over the accepted M.2b.1 source tree and run the existing command:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Build-And-Run.ps1" -VulkanPreview -Headless
```

Expected 77 Release CTest, 53 Headless CTest, 94 Node tests. Existing `native-assets` OpenGL checks remain; `native-hwnd-vulkan` now exercises material preview through the production Vulkan bridge with validation layers. It imports two known PNG fixtures in a disposable project, tests real pixel differences, cyan center, red/blue channel order, camera, primitive, lighting, background, missing resource, invalid camera recovery, double release and recreation, unchanged World export/get and zero main HWND framebuffer readback. The existing HWND camera/overlay/lighting/presentation checks remain.

Manual: set main editor Graphics API to Vulkan before opening Material Editor. Open a material, check `Vulkan · 384 × 384`, change color/texture, move camera, change shape/light/background, hide/restore Preview, close/reopen the window, save and verify linked objects update. Repeat with OpenGL (`OpenGL · 192 × 192`). Confirm scene camera and edits unaffected. Actual Windows acceptance is required before proceeding to M.3.
