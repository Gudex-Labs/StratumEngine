# Graphics backend plan (revised after user acceptance of 10.1.08.3.1)

Target: OpenGL 4.5 and Vulkan. Direct3D 11/12 are separate APIs, not modes of OpenGL or Vulkan, and have been removed from scope at the owner's request. No DirectX implementation or selector will be added. Reserved numeric ABI IDs stay reserved for binary compatibility.

- 10.1.08.2 Graphics abstraction: accepted.
- 10.1.08.3.1 Vulkan native preview: accepted on Windows, including Khronos validation.
- 10.1.08.3.2 Vulkan scene provider preview: real World and RenderDemo through an isolated Graphics v1 subset; static triangle batch, texture array and Win32 presentation. Windows compilation and GPU validation pending. This is not a production Core provider, and the normal editor still uses OpenGL.
- 10.1.08.3.3 Vulkan parity and lifecycle: persistent GPU resources with independent per-mesh draw submission, real target/render lifetime, grid, HDR, exposure, FXAA/MSAA, CSM, sky, picking, gizmos, HUD, timing, capabilities, resource statistics, diagnostic readback; integrate native editor lifecycle and test both APIs. Split into gated milestones if needed.
- 10.1.08.4 Direct3D: removed, do not implement.
- 10.1.08.5 Graphics API Selection & Integration QA: expose only validated OpenGL/Vulkan backends, persist selection, explicit startup failure, restart native process with fresh HWND and reload world. No pixel IPC, no silent OpenGL fallback masquerading as Vulkan.
- Resume 10.1.09 Infinite Grid and remaining approved roadmap after parity and selection.
