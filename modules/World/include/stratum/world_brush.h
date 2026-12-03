#ifndef STRATUM_WORLD_BRUSH_H
#define STRATUM_WORLD_BRUSH_H
#include <stratum/core/abi.h>
#define STRATUM_WORLD_BRUSH_ID "stratum.world.brush"
typedef struct StratumWorldBrushMesh {
    const void* vertices;
    const uint32_t* indices;
    uint32_t vertex_count,index_count,stride;
    uint64_t serial;
    float grid_step;
} StratumWorldBrushMesh;
typedef StratumResult (STRATUM_CALL *StratumWorldBrushReply)(void*,const StratumWorldBrushMesh*);
typedef struct StratumWorldBrushFunctions {
    StratumResult (STRATUM_CALL *mesh)(void*,StratumWorldBrushReply,void*);
} StratumWorldBrushFunctions;
#endif
