#ifndef STRATUM_MATERIALX_GRAPHICS_H
#define STRATUM_MATERIALX_GRAPHICS_H
#include <stratum/renderer.h>
/* Native ShaderGen bridge. Sources originate from the trusted Assets service,
   never from Electron. Borrowed memory is valid only during the call. */
#define STRATUM_MATERIALX_GRAPHICS_ID "stratum.graphics.materialx"
// Separate capability for backends supporting mixed scene draws.
#define STRATUM_MATERIALX_SCENE_ID "stratum.graphics.materialx_scene"
#define STRATUM_MATERIALX_VK_SCENE_ID "stratum.graphics.materialx_vk_scene"
#define STRATUM_MX_TEXTURE_LIMIT 18u /* 16 authored textures + 2 engine environment maps */
/* Explicit vertex tangent/bitangent streams in the same interleaved buffer. */
typedef struct StratumMxMeshDesc {
    StratumMeshDesc base;
    uint32_t tangent,bitangent;
} StratumMxMeshDesc;
typedef struct StratumMxProgramDesc {
    uint32_t size, texture_count;
    const char* vertex;
    const char* fragment;
    const char* const* sampler_names;
} StratumMxProgramDesc;
/* Vulkan capture needs both ShaderGen interfaces for reflection and resource IDs. */
typedef struct StratumMxVkProgramDesc {
    StratumMxProgramDesc base;
    const char* report;
    uint32_t report_size;
} StratumMxVkProgramDesc;
typedef struct StratumMxEnvironment {
    float intensity, yaw_degrees;
    uint32_t samples, radiance_mips, latlong;
} StratumMxEnvironment;
typedef struct StratumMxDraw {
    StratumDraw base;
    uint32_t texture_count;
    StratumRenderHandle textures[STRATUM_MX_TEXTURE_LIMIT];
    StratumMxEnvironment environment; /* Zero samples selects the built-in defaults. */
} StratumMxDraw;
typedef struct StratumMaterialXGraphicsFunctions {
    StratumResult (STRATUM_CALL *mesh)(void*,const StratumMxMeshDesc*,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *program)(void*,const StratumMxProgramDesc*,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *draw)(void*,const StratumMxDraw*);
} StratumMaterialXGraphicsFunctions;
#endif
