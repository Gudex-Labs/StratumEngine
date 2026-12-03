# Stage 10 — Brushes and CSG

## Architecture

`Stratum::Brush` is a native C++20 geometry library using the existing Stratum Math types. It generates Box, Wedge, Cylinder, Cone, Sphere and Staircase. Floor, Wall and Ceiling are Box presets. Faces are convex polygons with outward planes. BSP operations split and classify polygons for Union, Subtract and Intersect. Calculations use double precision in centimetres. Boundary edge splitting handles T-junctions before tessellation. The tessellator rejects non-manifold surfaces and emits indexed position, normal and UV data.

World stores original brush parameters, local TRS, group, order, operation and editable face/edge/vertex changes in schema-1 `.stratumscene`. A CSG group evaluates operations in order with serialized entity ID as a tie-breaker. An operation that would create an invalid editable solid fails before replacing the current state. Separate groups have independent Boolean results. The versioned `stratum.world.brush` service exposes the combined mesh on the owner thread. RenderDemo caches a GPU mesh by revision and releases replaced VBO, EBO and VAO resources. Renderer continues to own the resources and context-dependent teardown. `.stratumbrush` assets store reusable source parameters.

## How to verify

1. Run the Electron editor and open [Brush Workshop](../examples/BrushWorkshop/BrushWorkshop.stratum) from Project Manager. It is a separate example. The Blank template opens an empty level.
2. Click a wall in the viewport to select it in Outliner and Details. Switch Editing Mode to **Geometry Editing**. Select **Face**, **Edge** or **Vertex**, then click a visible source element or choose its index.
3. Try moving a selected element in centimetres or extruding a face. The highlighted outlines show source geometry. In Object mode use Q/W/E/R for Select/Translate/Rotate/Scale. Use **Snap** and the grid interval control to select 1/5/10/25/50/100/500/1000 cm.
4. Add Box or another brush and select **Additive**, **Subtractive** or **Intersection**. Brushes with the same CSG group interact. Use **CSG Order** if a cutter has to be evaluated after its operand.
5. Use Ctrl+Z/Ctrl+Y to undo/redo. Save with Ctrl+S or use File → Save Level As. Closing and reopening the project restores the active level and original editable geometry.

Brush Workshop contains 20 editable sources. Its rooms and corridor use subtractive door/window openings. It also contains a staircase and separate Union and Intersection examples.

## Tests and performance

| Check | Result |
| --- | --- |
| Release editor build and CTest | 57/57 |
| Headless Release build and CTest | 46/46 |
| npm test, TypeScript, Vite build | 40/40, passed, passed |
| Native live, axial viewport and soak | passed, 120 GPU frames across 3 soak lifecycles |
| Native World, tools, assets, brush and disk reopen | passed on the actual bridge |
| Registry scale and corruption | 1,000 files indexed, junction/traversal rejected, corrupt metadata left intact |
| Real Windows editor | Project Manager opened, Brush Workshop rendered, viewport picking matched Outliner/Details, Face selection highlighted, Top/Perspective switched, native thumbnails visible, 100% and 115% scale and maximize verified |

Release GTX 1050 Ti sample from the uncapped native bridge at 800×450 with 120 frames. Brush Workshop loaded and rebuilt in 39.12 ms in the final run. The scene submitted 2 draws including the grid and 2,850 triangles. RPC latency was 7.68 ms median and 11.46 ms P95. The Windows editor showed about 24 FPS with a 24 FPS cap at 928×480. One working-session sample measured about 424 MiB private memory across the editor processes and bridge. GPU mesh and framebuffer estimates come from Renderer counters.

Evidence stays in `out/stage10-qa`. The logs include `ctest.log`, `headless-ctest.log`, `npm-final-*.log`, `native-final-*.log`, `native-tools.log`, `native-assets-stress.log`, `native-levels.log`, and `desktop-memory.json`. Desktop captures include `editor-final.jpg`, `brush-face.jpg`, `brush-top-view.jpg`, and `content-thumbnails.jpg` and `editor-scale-115.jpg`.

## Limits

- Source solid edits are constrained to planar, closed, convex results. Composite staircase geometry and complex edge/vertex changes can be rejected. Groups represent separate Boolean results.
- Gizmo world transforms that require shear are rejected. Sub-object edits support local numeric delta and scale with grid snapping, plus viewport selection and face extrusion. Arbitrary surface-to-surface snapping is outside the current implementation.
- Asset IDs survive moves performed in the browser. An external move can appear as a missing asset plus a new path. The asset browser supports native primitives, brushes, levels and shaders; additional importer formats are outside this milestone.
- The observed desktop used a 1280×720 Project Manager and a 1440×853 editor surface. 1920×1080 and a second DPI display were unavailable for desktop QA. This milestone’s automated CTest run uses Release.
