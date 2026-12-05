# Work with texture maps in Material Editor

Use **Texture Sample** for a color map and **Texture Channel** when you need one channel from an image. Each material can use up to eight distinct textures. Several nodes can read different channels from the same image while sharing its texture slot.

1. In **Content Browser**, import the color image with **Import Textures**. Use **Import Linear Textures** for images that store values such as roughness, metalness or ambient occlusion.
2. Open a material. Add a **Texture Sample**, pick the color image in **Details** and connect it to **Base Color**.
3. Add a **Texture Channel** and pick the data image. Choose **Red**, **Green**, **Blue** or **Alpha** in **Details**. Connect the result to a scalar input like **Roughness**.
4. For an ORM image, connect red to **Ambient Occlusion**, green to **Roughness** and blue to **Metallic**. Use a Texture Channel node for each connection.
5. Review the material in **Preview** and save it. Objects and brush faces that already use the material pick up the saved changes automatically.

You can also connect a second color sample through **Multiply** or **Add**, or use **One Minus** to invert a channel. The editor upgrades the graph when you add a second sample or a channel node. Existing graphs continue to open in their original format.

OpenGL uses native textures at their imported sizes. This version of Vulkan samples maps from a 256 × 256 texture array. Normal maps and transparency each require their corresponding surface inputs and rendering support.
