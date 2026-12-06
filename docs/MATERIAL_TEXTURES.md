# Author materials in Stratum Editor

In **Content Browser**, right-click the asset area and choose **Material** to create a native `.mtlx` asset. Name it, then double-click to open it. The **Graph**, **Surface**, and **MaterialX XML** tabs edit the same document.

## Light materials with an HDRI

1. Open **Window → Environment Lighting** in Stratum Editor.
2. Select **Studio** or a 2:1 equirectangular HDR asset from the project. **Import HDRI…** adds a Radiance `.hdr` image to Project Content and selects it.
3. Set **Intensity** to adjust the brightness of indirect light and reflections. Set **Rotation** to turn the environment around the scene’s vertical axis. Increase **Reflection Samples** for smoother highlights at a higher GPU cost.
4. Select **Apply**. The project saves these settings in `Config/Environment.json` and uses them in the lit viewport and the MaterialX preview. Project settings apply to every level. **Restore Studio Defaults** resets the controls.

The viewport's Sky control still governs the visible background. Stratum uses Studio lighting if a previously selected HDRI asset becomes unavailable, and resumes using the HDRI when the asset is restored.

Enable **Preview Lighting** and select a shadow resolution in the viewport to see the scene's directional light cast shadows on MaterialX surfaces. HDRI lighting, reflections, and emission remain visible in shaded areas.

## Cutouts and transparent surfaces

Open **Surface → Rendering** in MaterialX Editor. Choose **Masked** for a fence, foliage, or other cutout. Feed a grayscale image into **Opacity** and set **Opacity Cutoff**. If the mask is stored in an image's alpha channel, use a Color4 Image and connect its alpha through Separate and Float-to-Color3 Convert nodes. Surviving pixels write depth and cast shadows with the same cutoff.

Choose **Translucent** to see through a surface or **Additive** for effects that brighten what is behind them. Both participate in depth testing and draw from back to front after opaque geometry. Turn on **Two Sided** for cards or other surfaces that should be visible from either side. The **Automatic** mode uses translucency when the graph supplies opacity.

The MaterialX viewport and preview use these settings on OpenGL and Vulkan. Blended surfaces are sorted by draw center, so intersecting transparent geometry can still show ordering artifacts. Optical transmission and refraction require separate render passes.

## Build a graph

- Use **Add Node** and choose **Image Texture**. Select a project image on the node. Choose **Color (RGB)** for a diffuse map, **Color + Alpha (RGBA)** to separate channels, **Grayscale data** for a scalar map, or **Normal or vector data** for a normal map.
- Drag a wire from an output to a compatible input. You can also click the output first, then the input. Select a node to see values, texture thumbnails, and the **Disconnect** control in **Node Details**. A **Reroute** node moves a wire around other nodes.
- Scroll to zoom around the cursor, middle-drag to pan, or drag on empty canvas to select a group. Hold Shift to extend the selection. The toolbar has **Find**, **Fit**, alignment, horizontal distribution, and **Remove Unused**. Click the minimap to jump to an area.
- Use Ctrl+C and Ctrl+V to copy and paste within the open graph, Ctrl+D to duplicate, and Ctrl+Z or Ctrl+Y to undo or redo. **Comment Box** groups nodes visually. Drag its header handle to position it independently, and edit its title in place.
- **Refresh Preview** renders your draft. The **Shading** selector switches between lit studio preview and **Base Color**, which shows the color without material reflections. **Save & Preview** publishes the material to linked meshes and Brush faces.
- Orbit by dragging the preview, or zoom with the mouse wheel. Studio mode renders the preview mesh on a ground plane. Toggle **Stage** in **Preview settings** to inspect the mesh in isolation.
- Open **Parameters** to add a named scalar, color, Boolean, integer, or vector. Edit its name and value in **Node Details**, then connect the same output to any compatible inputs. The name and all connections are saved with the `.mtlx` file.
- MaterialX Editor and Texture Editor are top-level Windows windows. Use their custom title bars to move, minimize, maximize, or close them, or switch between them from the taskbar.

## Apply a diffuse map to a mesh

1. Import the diffuse or albedo image as a color texture. In **Content Browser**, right-click it and choose **Create Material from Base Color**. The new material has the color texture connected and a starting roughness of 0.55.
2. To repair an existing graph, select its **Image Texture** and choose **Use as Base Color** in Node Details. If the image was connected to **Base Weight**, this moves the connection to **Base Color**. Base Weight controls the strength of the layer.
3. Select the destination meshes, then right-click the material and choose **Assign to Selected Meshes**. One Undo restores their previous materials. Brush faces are assigned through the **Surface** panel.

## Connect a packed texture

1. Import color maps with **Import Textures**. For an ORM map or normal map, choose **Import Linear Textures**.
2. Add **Image Texture**, choose the packed ORM texture, and set its output to **Color + Alpha (RGBA)**.
3. Connect it to **Separate RGBA**. Connect **Green** to **Roughness** and **Blue** to **Metalness**. Red and Alpha are available for other scalar inputs. Standard Surface has no dedicated ambient occlusion input.
4. Add an **Image Texture** in **Color (RGB)** mode for Base Color. For a normal map, choose a linear texture and **Normal or vector data**, link it through **Normal Map**, and connect that output to **Normal**. Adjust **Scale** on the Normal Map node.
5. Save and check the material on a sphere, cube, or plane. Assign it to a mesh from Content Browser or choose it in the Brush **Surface** panel.

## Check roughness and reflections

- Choose **Roughness** in the preview shading menu to inspect the value reaching the surface. White represents high roughness and dark values make reflections sharper.
- Connect standalone roughness maps using **Grayscale data** and normal maps using **Normal or vector data**. These modes sample the original values as linear data, even when the source asset was imported as sRGB. For a packed ORM texture read through **Color + Alpha**, import the texture as linear.
- Roughness controls how wide reflections spread. Metallic controls how much the surface behaves like a metal. For brick, unlink a shared metallic input with **Set Metallic to 0** in **Surface**, leaving the roughness input connected. **Specular** independently changes the strength of the dielectric reflection.

## Inspect and adjust textures

Double-click a texture in **Content Browser** to open **Texture Editor**. Inspect RGBA or an individual channel, choose a preview mip level, and adjust maximum size, filtering, addressing, anisotropy or **Flip Green Channel**. Save publishes settings under the existing asset ID. Reimport uses the current settings and keeps the same ID.

OpenGL and Vulkan use rectangular textures and their uploaded formats. Use sRGB for color, linear for packed data and normal maps, and HDR for images with floating-point range. The texture preview is a small CPU image. The live material preview uses the native GPU sampler.
