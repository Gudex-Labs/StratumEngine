#ifndef STRATUM_WORLD_H
#define STRATUM_WORLD_H

#include <stratum/core/abi.h>

#define STRATUM_WORLD_ID "stratum.world"
#define STRATUM_WORLD_VERSION 1u
#define STRATUM_WORLD_MAX_JSON 2000000u

enum { STRATUM_WORLD_EMPTY=0, STRATUM_WORLD_CUBE, STRATUM_WORLD_SPHERE, STRATUM_WORLD_PLANE };

typedef struct StratumWorldDraw {
    uint64_t entity;
    uint32_t primitive;
    float matrix[16];
    float tint[4];
} StratumWorldDraw;

typedef StratumResult (STRATUM_CALL *StratumWorldText)(void*,const char*,uint32_t);
typedef StratumResult (STRATUM_CALL *StratumWorldVisitor)(void*,const StratumWorldDraw*);

typedef struct StratumWorldFunctions {
    /* JSON bytes and callbacks are valid during this call on the owner thread.
       The response is {ok,result} or {ok,error}; ABI errors use StratumResult. */
    StratumResult (STRATUM_CALL *request)(void*,const char*,uint32_t,StratumWorldText,void*);
    /* NOT_FOUND means no editor world is open; an open blank world visits zero items. */
    StratumResult (STRATUM_CALL *visit)(void*,StratumWorldVisitor,void*);
} StratumWorldFunctions;

// Independent preview material query; the v1 World table and draw layout stay unchanged.
#define STRATUM_WORLD_PREVIEW_MATERIAL_ID "stratum.world.preview_material"
#define STRATUM_WORLD_PREVIEW_MATERIAL_VERSION 1u
enum { STRATUM_PREVIEW_NONE=0, STRATUM_PREVIEW_CONCRETE, STRATUM_PREVIEW_BRICK,
       STRATUM_PREVIEW_STEEL, STRATUM_PREVIEW_ASPHALT, STRATUM_PREVIEW_TILE, STRATUM_PREVIEW_COUNT };
typedef struct StratumWorldPreviewMaterialFunctions {
    StratumResult (STRATUM_CALL *get)(void*,uint64_t,uint32_t*);
} StratumWorldPreviewMaterialFunctions;
#endif
