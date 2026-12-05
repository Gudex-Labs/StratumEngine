# Work with texture maps in Material Editor

Use **Texture Sample** for a color map and **Texture Channel** when you need one channel from an image. Each material can use up to eight distinct textures. Several nodes can read different channels from the same image while sharing its texture slot.

1. In **Content Browser**, import the color image with **Import Textures**. Use **Import Linear Textures** for images that store values such as roughness, metalness or ambient occlusion.
2. Open a material. Add a **Texture Sample**, pick the color image in **Details** and connect it to **Base Color**.
3. Add a **Texture Channel** and pick the data image. Choose **Red**, **Green**, **Blue** or **Alpha** in **Details**. Connect the result to a scalar input like **Roughness**.
4. For an ORM image, connect red to **Ambient Occlusion**, green to **Roughness** and blue to **Metallic**. Use a Texture Channel node for each connection.
5. Review the material in **Preview** and save it. Objects and brush faces that already use the material pick up the saved changes automatically.

You can also connect a second color sample through **Multiply** or **Add**, or use **One Minus** to invert a channel. The editor upgrades the graph when you add a second sample or a channel node. Existing graphs continue to open in their original format.

OpenGL and Vulkan sample each texture at its imported dimensions, including rectangular images. Use sRGB for color images and linear for packed data maps. HDR images retain their floating-point range. The **Alpha** channel remains available as data for the graph.

## Texture Editor (completion package 01)

Double-click a texture in Content Browser to open Texture Editor. Use the context command **Create Material from Texture** for the old quick-create workflow. Save (Ctrl+S) publishes settings under the same resource ID; Revert restores the saved settings. Reimport uses the trusted file picker and preserves the settings and ID. Save before reimporting.

Inspect RGBA/R/G/B/A, choose a CPU preview mip, pan and zoom, or Fit. Checkerboard displays alpha. Imported size is the source payload size, target GPU size is calculated from Maximum Size while preserving the aspect ratio. Estimated storage is the uncompressed pixel/mip size, not measured VRAM. Preview is a bounded CPU inspection image (max 256 per axis); HDR is clamped to LDR and preview mip filtering can differ from the device.

Settings: sRGB/Linear (RGBA8 reinterpretation, not destructive pixel conversion), Maximum Size, Generate Mipmaps, Nearest/Bilinear/Trilinear, Clamp/Repeat/Mirror independently for U/V, requested 1x–16x anisotropy (device-clamped), Flip Green Channel for linear RGBA8. Both native backends receive these settings. Formats that cannot be filtered/blitted use supported device behavior. No GPU BC, EXR, cubemap, actual Normal Mapping or compression editor yet.

Texture v3: `STRTEX03`, little-endian width/height/format followed by seven uint32 values: mipmaps, filter, address_u, address_v, max_size, flip_green, anisotropy, then original tightly packed bottom-up pixels. v1/v2 remain readable with default settings. Save never changes the decoded source pixel payload; prepared textures are derived during upload. Existing asset IDs and levels are preserved. Default imports use v2; changing settings saves v3.

Up to eight distinct texture bindings per material, but no longer eight per whole scene. RenderDemo uses an LRU (128 entries, 512 MiB estimated texture storage including mip levels, per instance) and pins all current-submission references. Budget exhaustion is diagnosed with a warning and checkerboard. This is not a global VRAM allocator or streaming solution.
