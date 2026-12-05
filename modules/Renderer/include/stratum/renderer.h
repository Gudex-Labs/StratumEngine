#ifndef STRATUM_RENDERER_H
#define STRATUM_RENDERER_H
#include <stratum/core/abi.h>

#define STRATUM_RENDERER_ID "stratum.renderer"
#define STRATUM_RENDERER_VERSION 1u
#define STRATUM_NO_ATTRIBUTE UINT32_MAX

typedef uint64_t StratumRenderHandle;
enum { STRATUM_VERTEX_BUFFER=1, STRATUM_INDEX_BUFFER, STRATUM_MESH, STRATUM_TEXTURE,
       STRATUM_PROGRAM, STRATUM_TARGET };
enum { STRATUM_TRIANGLES=1, STRATUM_LINES };
enum { STRATUM_RGBA8=1, STRATUM_SRGBA8, STRATUM_RGBA16F };
enum { STRATUM_LIT=1, STRATUM_UNLIT, STRATUM_WIREFRAME, STRATUM_NORMALS, STRATUM_DEPTH };

typedef struct StratumBufferDesc {
    uint32_t size, kind, dynamic;
    uint64_t bytes;
    const void* data;
} StratumBufferDesc;

typedef struct StratumMeshDesc {
    uint32_t size, topology, vertex_count, index_count;
    uint32_t stride, position, normal, uv, color;
    StratumRenderHandle vertices, indices;
} StratumMeshDesc;

typedef struct StratumTextureDesc {
    uint32_t size, width, height, stride, format;
    uint32_t linear_filter, repeat, mipmaps;
    uint64_t bytes;
    const void* rgba;
} StratumTextureDesc;
/* Optional size-tagged extension. Base-only callers keep the original behavior.
   filter: 0 nearest, 1 bilinear (nearest mip), 2 trilinear; address: 0 clamp, 1 repeat, 2 mirror. */
typedef struct StratumTextureDescEx {
    StratumTextureDesc base;
    uint32_t filter, address_u, address_v, anisotropy;
} StratumTextureDescEx;

typedef struct StratumGpuInfo {
    uint32_t size, gl_major, gl_minor, profile_mask, flags, default_srgb;
    uint32_t max_texture, max_attributes, max_samples, max_ubo_bindings, max_ubo_size;
    char vendor[128], renderer[160], version[128], glsl[128];
} StratumGpuInfo;

typedef struct StratumRenderFrame {
    uint32_t size;
    StratumRenderHandle target;
    uint64_t tag;
    float view_projection[16];
    float eye[3], light[3], clear[4];
} StratumRenderFrame;

typedef struct StratumDraw {
    uint32_t size, mode;
    StratumRenderHandle mesh, texture, program;
    float model[16], tint[4];
    float specular, shininess;
} StratumDraw;

typedef struct StratumRenderStats {
    uint32_t size, draws, triangles, lines;
    uint32_t buffers, meshes, textures, programs, targets, queries;
    uint64_t storage_bytes, submitted_frames, gpu_dropped;
    uint64_t gl_errors, debug_high, debug_medium, debug_medium_performance;
} StratumRenderStats;

typedef struct StratumGpuTime { uint64_t tag, elapsed_ns; } StratumGpuTime;

typedef struct StratumRendererFunctions {
    StratumResult (STRATUM_CALL *buffer)(void*, const StratumBufferDesc*, StratumRenderHandle*);
    StratumResult (STRATUM_CALL *update)(void*, StratumRenderHandle, uint64_t, const void*, uint64_t);
    StratumResult (STRATUM_CALL *mesh)(void*, const StratumMeshDesc*, StratumRenderHandle*);
    StratumResult (STRATUM_CALL *texture)(void*, const StratumTextureDesc*, StratumRenderHandle*);
    StratumResult (STRATUM_CALL *program)(void*, const char* vertex, const char* fragment, StratumRenderHandle*);
    StratumResult (STRATUM_CALL *target)(void*, uint32_t, uint32_t, StratumRenderHandle*);
    StratumResult (STRATUM_CALL *resize)(void*, StratumRenderHandle, uint32_t, uint32_t);
    StratumResult (STRATUM_CALL *destroy)(void*, StratumRenderHandle);
    StratumResult (STRATUM_CALL *begin)(void*, const StratumRenderFrame*);
    StratumResult (STRATUM_CALL *draw)(void*, const StratumDraw*);
    StratumResult (STRATUM_CALL *end)(void*, uint32_t display_width, uint32_t display_height);
    StratumResult (STRATUM_CALL *read)(void*, StratumRenderHandle, uint8_t*, uint64_t bytes);
    StratumResult (STRATUM_CALL *info)(void*, StratumGpuInfo*);
    StratumResult (STRATUM_CALL *stats)(void*, StratumRenderStats*);
    StratumResult (STRATUM_CALL *gpu_time)(void*, StratumGpuTime*);
} StratumRendererFunctions;
#endif
