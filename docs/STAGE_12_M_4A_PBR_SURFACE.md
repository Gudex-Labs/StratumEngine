# Stage 12.M.4a — PBR Surface Foundation

Prerequisite: Stage 12.M.3b.2 Hotfix 01 accepted, 33/33 checks, 8/10.

## Native surface contract

The existing v1 graph schema / v2 material envelope and linked scene resources remain unchanged. A graph without a connected PBR pin keeps the accepted legacy Phong lighting exactly. Connecting any PBR pin opts into the new common surface shader in both native pipelines. The compiled legacy descriptor still stores only Base Color/preset/texture; it is a compatibility cache, not a complete PBR description. The saved graph is authoritative. Do not assign detached legacy descriptors to preserve PBR. Unlit, Normals, Depth and Wireframe keep their diagnostic meaning; Emissive is visible in Lit.

| Pin | Type | Default (when PBR active) |
| --- | --- | --- |
| Base Color | RGB or Float | Existing default .75,.78,.82 |
| Metallic | Float | 0 |
| Specular | Float | .5 (dielectric F0 = .04) |
| Roughness | Float | .5 |
| Emissive Color | RGB or Float | 0 |
| Ambient Occlusion | Float | 1 |

Constant and Scalar Parameter (defaults only), Vector Parameter, Add, Multiply, One Minus and Reroute work for these new inputs, within the existing normalized ranges. Float inputs do not implicitly reduce RGB. Additional PBR inputs cannot sample textures yet; the single supported Base Color texture/preset contract remains. Invalid links are rejected on native compile and save. All five outputs are present in typed IR and generated GLSL, and SDK validation now includes a PBR fragment with fixed reference lighting. The actual scene uses real camera/light/shadow data.

GGX normal distribution, height-correlated Smith visibility, Schlick Fresnel and a metallic/dielectric diffuse/specular split are shared between the two API shader generators. Roughness is clamped to .045..1 during shading to avoid a singularity. AO attenuates the approximate hemisphere ambient, not direct light or emission. Existing HDR/post-processing and shadow visibility are retained. This is direct-light PBR with approximate ambient, not environment IBL, reflection probes, physically accurate indirect light or GI. Emission is normalized 0..1, not HDR artist intensity, bloom or lighting of other objects. Normal maps, linear data textures, multiple samplers, extended math/UV expressions and tangent basis are later M.4 gates. Parameter instances, opacity and advanced domains remain later gates. Existing graph/program capacity and fallback limits are unchanged; compilation remains synchronous. Legacy graph source and descriptor behavior remain unchanged when no new pin is connected.

OpenGL's linked shader can optimize unused Phong uniforms out. PBR-generated variants allow these optional locations (including lighting/tint inputs that a constant-folded variant may remove) without weakening the original shader interface. OpenGL ignores writes to uniform location -1. The required position/normal/transform/mode interface remains checked.

## QA

- Local 105/105 Node.js tests; MaterialEditor TSX transpile; four existing CPU material tests passed with new validation/IR/scene source cases. Seven generated Vulkan scene shader variants; SDK tests now cover seven cases (14 standalone shaders plus seven native Vulkan fragments). Actual Windows SDK compile remains required.
- Local real Mesa llvmpipe OpenGL 4.5 Device: previous graph/descriptor pixel parity, all five PBR outputs, texture sampling, cache restoration, unchanged Unlit; zero GL errors/leaks. Actual RenderDemo/World/Device with platform test stubs: sphere preview pixels using the same JS fixture as Windows, linked Brush PBR refresh, scene/UV isolation. Native sphere 192px changed pixels (RGB delta >=3): metallic 5353, roughness 443, specular 648, AO 5353; emissive center 231,0,0.
- Windows QA extends native-assets and native-hwnd-vulkan: sample actual PBR preview for each pin, require visible object/background, AO darkening, black base red emission, exact cache restoration within pixel tolerance; update linked GL cube with saved PBR graph; in Vulkan Lit switch red/blue/restored emission on a black linked cube, compare native projected target and two reference cubes, pipeline counters, no scene edits and zero main viewport readback. Windows GPU results not claimed before user run.
- Existing Build-And-Run.ps1 unchanged; its content hash groups already include all edited native source headers and C++ tests. Existing 105 Node / 82 Release / 56 Headless CTest / 3 Vulkan GPU CTest counts unchanged (expanded coverage within existing tests). No new dependencies.

## Manual acceptance

Run the existing Build-And-Run.ps1 -VulkanPreview -Headless after extracting the patch over the approved M.3b.2 HF01. Open Material Editor in each API. Connect Vector Parameter (.55,.30,.12) to Base Color and Constant .45 to Roughness. Vary Roughness .15..1, connect Metallic 0 then 1, Specular 0 then 1, AO 0 then 1. Rotate Sphere and change lighting; verify differences. Connect RGB [0,0,0] to Base Color and RGB [1,0,0] to Emissive Color, with Specular 0 and AO 0: surface visibly red in Lit. Save on a linked cube and brush face; change emission to blue, save again without reassigning. Verify unchanged UVs, level and old materials. Open Stats and Build SPIR-V. Reopen graph and verify persisted links. Normal / Opacity remain disabled; Texture Sample to Metallic must report an error rather than discard the texture.

Next gate M.4b: data-texture color spaces, multiple PBR texture bindings, Normal Map and extended expressions. No Stage 13 before final Material Editor acceptance.
