# Stage 08 — Outliner, Details and Viewport Tools

The existing Outliner renders the live hierarchy. Click selects, Ctrl toggles, Shift selects a visible range, F2 renames, Delete deletes selected subtrees and Ctrl+D duplicates. Dragging an entity to a parent uses the native cycle and TRS checks. The visibility icon applies the native Visibility component. Right-click opens object or creation commands.

Details consumes component schemas from World, supports common values across selection, applies numeric inputs on Enter and cancels input on Escape. Axis controls support mouse drags. Component add, remove, edit and reset use native commands. Model matrices and authoritative local TRS stay in C++.

Viewport picking derives a ray from the actual last frame camera and pixel extent. It intersects native primitive bounds/surfaces in each entity’s local space and sorts hits in world space. Q selects, W translates, E rotates and R scales. While mouse navigation is active, movement keys control the camera. F focuses the primary entity. The reset-camera button remains available. The native solver produces projected gizmo axes and rings for a lightweight SVG overlay. World/local axes, snapping and gesture cancel are available. Operations that would require unrepresentable shear are rejected.

Ctrl+Z undoes, Ctrl+Y or Ctrl+Shift+Z redoes. Native history is bounded, belongs to a particular level generation and commits a complete gizmo gesture as one edit. Stage 08 Release CTest passed 53/53, including perspective/top picking, snapped movement, one-step undo/redo and cancellation. Electron tests passed 40/40, typecheck and build passed. Evidence is in `out/stage08-qa`.
