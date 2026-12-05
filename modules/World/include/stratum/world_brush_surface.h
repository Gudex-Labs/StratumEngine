#ifndef STRATUM_WORLD_BRUSH_SURFACE_H
#define STRATUM_WORLD_BRUSH_SURFACE_H
#include <stratum/world_brush.h>
#define STRATUM_WORLD_BRUSH_SURFACE_ID "stratum.world.brush_surface"
/* Each batch is complete, with indices local to its own vertex array. Pointers
   valid only during the callback. An empty list means use legacy brush mesh. */
typedef struct StratumBrushSurfaceBatch {
    const void* vertices;
    const uint32_t* indices;
    uint32_t vertex_count,index_count,stride,material;
    float tint[4];
} StratumBrushSurfaceBatch;
typedef StratumResult (STRATUM_CALL *StratumBrushSurfaceReply)(void*,uint64_t,float,const StratumBrushSurfaceBatch*,uint32_t);
typedef struct StratumBrushSurfaceFunctions {
    StratumResult (STRATUM_CALL *batches)(void*,StratumBrushSurfaceReply,void*);
} StratumBrushSurfaceFunctions;
#endif
