#ifndef STRATUM_GRAPHICS_H
#define STRATUM_GRAPHICS_H
#include <stratum/renderer.h>
#include <stratum/render_pipeline.h>
#include <stratum/editor_lighting.h>
#include <stratum/editor_grid.h>

// Versioned, API-neutral scene submission. The legacy Renderer v1 table is unchanged.
#define STRATUM_GRAPHICS_ID "stratum.graphics"
#define STRATUM_GRAPHICS_VERSION 1u
// Identifiers are reserved, not an enumeration of installed/working backends.
enum { STRATUM_GRAPHICS_OPENGL=1, STRATUM_GRAPHICS_VULKAN=2, STRATUM_GRAPHICS_D3D11=3 };
enum { STRATUM_BUILTIN_WORLD_ALBEDO=1 };
enum { STRATUM_GRAPHICS_HDR=1u, STRATUM_GRAPHICS_FXAA=2u, STRATUM_GRAPHICS_SHADOWS=4u,
       STRATUM_GRAPHICS_GRID=8u, STRATUM_GRAPHICS_TIMESTAMPS=16u, STRATUM_GRAPHICS_READBACK=32u };
// Canonical camera matrices: column major RH, clip Z [-w,+w], Y up.
// Backend converts to its own clip conventions; callers never adjust matrices by API.
// Handles are opaque, valid only in the owning device/session. Upload bytes are borrowed
// only for the duration of a call. All calls run on the owning render thread.
// read_rgba8 is explicit diagnostic/thumbnail readback, bottom row first, sRGB RGB + linear alpha.
typedef struct StratumGraphicsCaps {
    uint32_t size, api, major, minor, features, max_texture, max_samples;
    char vendor[128], adapter[160], version[128];
} StratumGraphicsCaps;
typedef struct StratumGraphicsStats {
    uint32_t size, draws, triangles, lines, buffers, meshes, textures, programs, targets, queries;
    uint64_t storage_bytes, submitted_frames, gpu_dropped, errors, debug_high;
} StratumGraphicsStats;
typedef struct StratumGraphicsFunctions {
    StratumResult (STRATUM_CALL *buffer)(void*,const StratumBufferDesc*,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *update)(void*,StratumRenderHandle,uint64_t,const void*,uint64_t);
    StratumResult (STRATUM_CALL *mesh)(void*,const StratumMeshDesc*,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *texture)(void*,const StratumTextureDesc*,StratumRenderHandle*);
    // No API-specific source filenames in this interface; program 0 is the default scene material.
    StratumResult (STRATUM_CALL *builtin_program)(void*,uint32_t,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *target)(void*,uint32_t,uint32_t,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *resize)(void*,StratumRenderHandle,uint32_t,uint32_t);
    StratumResult (STRATUM_CALL *destroy)(void*,StratumRenderHandle);
    StratumResult (STRATUM_CALL *configure_pipeline)(void*,const StratumPipelineOptions*);
    StratumResult (STRATUM_CALL *pipeline_info)(void*,StratumPipelineInfo*);
    StratumResult (STRATUM_CALL *configure_lighting)(void*,const StratumEditorLightingOptions*);
    StratumResult (STRATUM_CALL *prepare_lighting)(void*,const StratumRenderFrame*,const float*,uint32_t,const StratumDraw*,uint32_t);
    StratumResult (STRATUM_CALL *lighting_info)(void*,StratumEditorLightingInfo*);
    StratumResult (STRATUM_CALL *begin)(void*,const StratumRenderFrame*);
    StratumResult (STRATUM_CALL *draw)(void*,const StratumDraw*);
    StratumResult (STRATUM_CALL *grid)(void*,const StratumEditorGridDesc*);
    StratumResult (STRATUM_CALL *end)(void*,uint32_t,uint32_t);
    StratumResult (STRATUM_CALL *read_rgba8)(void*,StratumRenderHandle,uint8_t*,uint64_t);
    StratumResult (STRATUM_CALL *capabilities)(void*,StratumGraphicsCaps*);
    StratumResult (STRATUM_CALL *stats)(void*,StratumGraphicsStats*);
    StratumResult (STRATUM_CALL *gpu_time)(void*,StratumGpuTime*);
} StratumGraphicsFunctions;
#endif
