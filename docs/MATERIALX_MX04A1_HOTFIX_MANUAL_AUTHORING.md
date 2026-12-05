# MX.04a.1 Hotfix 01 — MaterialX manual authoring access

Base: approved MX.04a.1 HDR IBL Foundation and all preceding reset/MX patches. No renderer/shader replacement or new packages. This is an early Standard Surface editor, not the planned complete node graph editor.

- Double-click a `.mtlx` or choose Open. Edit numeric/color inputs and independent Base Color, Metallic, Roughness, Specular, Normal and Emission texture links. The browser edits the actual MaterialX XML; native MaterialXCore validation and ShaderGen remain authoritative. Use Linear textures for data/normal maps. Individual scalar images use the stock float image node; packed-channel selection is not provided in this UI.
- Save & Preview publishes through the existing conflict-checked asset service, then requests a real native MaterialX preview for the current graphics API. The preview shows the saved document, not uncommitted drafts. Orbit is applied on pointer release; Apply View updates distance/light angle. Existing complex documents can be inspected/edited in the XML tab. Replacing custom connections is explicit; unrelated nodes are preserved. Only editor-owned unreferenced map nodes are pruned. The surface controls cover a subset of Standard Surface, with defaults for the current standard definition, not every version of every NodeDef.
- Close the child editor to refresh Content Browser. Drag a `.mtlx` to a mesh in the native viewport or its Details panel, or select a mesh and use Assign to Selected Entity. Native HWND drag uses a target-only mesh probe, no misleading legacy hover material. For Brush use face selection and Surface > Material asset > Apply Surface. Saving a linked `.mtlx` uses the existing native live-update mechanism.
- Texture Editor is unchanged. No new CSM, transparency, HDRI settings or async compilation is implemented here. Those remain scheduled, after practical authoring access is accepted. The full graphical node editor remains pending.

## Validation performed

- Node.js 105/105 (existing 103 plus 2 new session/IPC tests; existing native drag IPC test extended).
- Chromium DOM XML authoring test: four independent maps, types, normal strength, replacement/pruning, unrelated graph preservation, invalid value rejection. Local test loaded the module source into an inline browser module because file navigation is blocked in this environment. Standalone fixture: `UI/Electron/tests/mx-surface.browser.html` (serve locally, e.g. with Vite development server).
- TypeScript TSX transpile syntax check, World C++ syntax check. No full TypeScript typecheck, production Vite build, Windows MSVC, actual Electron window, HWND drag or physical GPU tests executed locally. Run existing Build-And-Run.ps1 and manually check both APIs.

## Manual acceptance

Create a material, rename it inline, open it, assign separate imported textures, set normal strength, Save & Preview, close/reopen, drag to a mesh, edit/save again, check scene update, assign to a Brush face with Surface panel, switch API after closing the asset editor, repeat preview and assignment. Existing GPU tests must pass without changes to their pixel thresholds.
