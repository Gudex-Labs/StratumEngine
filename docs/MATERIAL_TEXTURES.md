# Author materials in Stratum Editor

In **Content Browser**, right-click the asset area and choose **Material** to create a native `.mtlx` asset. Name it, then double-click to open it. The **Graph**, **Surface**, and **MaterialX XML** tabs edit the same document.

## Build a graph

- Use **Add Node** or right-click the canvas. Search by name or type to find constants, images, channel operations, normal maps, and other expressions supported by the current preview. The editor gets pin types and default values from the MaterialX library.
- Drag a wire from an output to a compatible input. You can also click the output first, then the input. Select a node to see values, texture thumbnails, and the **Disconnect** control in **Node Details**. A **Reroute** node moves a wire around other nodes.
- Scroll to zoom around the cursor, middle-drag to pan, or drag on empty canvas to select a group. Hold Shift to extend the selection. The toolbar has **Find**, **Fit**, alignment, horizontal distribution, and **Remove Unused**. Click the minimap to jump to an area.
- Use Ctrl+C and Ctrl+V to copy and paste within the open graph, Ctrl+D to duplicate, and Ctrl+Z or Ctrl+Y to undo or redo. **Comment Box** groups nodes visually. Drag its header handle to position it independently, and edit its title in place.
- Use **Save & Preview** to validate and save the document, then render it using the active graphics API. Objects and brush faces linked to the same asset receive the saved material.

## Connect a packed texture

1. Import color maps with **Import Textures**. For an ORM map or normal map, choose **Import Linear Textures**.
2. In **Graph**, add an **Image** with the `color4` output type, and choose the packed ORM texture.
3. Connect the image to **Separate4**. Connect `outg` to Standard Surface **Specular Roughness** and `outb` to **Metalness**. The red and alpha values are available on `outr` and `outa` for inputs of the same type. Standard Surface has no dedicated ambient occlusion input.
4. Add a separate `color3` **Image** for Base Color. For normal mapping, use a linear `vector3` Image into **Normalmap**, then connect its output to **Normal**. Adjust **Scale** on Normalmap for strength.
5. Save and check the material on a sphere, cube, or plane. Assign it to a mesh from Content Browser or choose it in the Brush **Surface** panel.

## Inspect and adjust textures

Double-click a texture in **Content Browser** to open **Texture Editor**. Inspect RGBA or an individual channel, choose a preview mip level, and adjust maximum size, filtering, addressing, anisotropy or **Flip Green Channel**. Save publishes settings under the existing asset ID. Reimport uses the current settings and keeps the same ID.

OpenGL and Vulkan use rectangular textures and their uploaded formats. Use sRGB for color, linear for packed data and normal maps, and HDR for images with floating-point range. The texture preview is a small CPU image. The live material preview uses the native GPU sampler.
