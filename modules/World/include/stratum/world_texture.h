#ifndef STRATUM_WORLD_TEXTURE_H
#define STRATUM_WORLD_TEXTURE_H
#include <stratum/core/abi.h>
#define STRATUM_WORLD_TEXTURE_ID "stratum.world.texture"
#define STRATUM_WORLD_TEXTURE_ID_CAPACITY 64u
/* New optional service; existing mesh and brush surface ABI remains unchanged. */
typedef struct StratumWorldTextureFunctions {
    StratumResult (STRATUM_CALL *mesh)(void*,uint64_t,char*,uint32_t);
    StratumResult (STRATUM_CALL *surface)(void*,uint64_t,uint32_t,char*,uint32_t);
} StratumWorldTextureFunctions;
#endif
