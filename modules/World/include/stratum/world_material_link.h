#ifndef STRATUM_WORLD_MATERIAL_LINK_H
#define STRATUM_WORLD_MATERIAL_LINK_H
#include <stratum/core/abi.h>
#define STRATUM_WORLD_MATERIAL_LINK_ID "stratum.world.material_link"
typedef struct StratumWorldMaterialLinkFunctions {
    StratumResult (STRATUM_CALL *mesh)(void*,uint64_t,char*,uint32_t);
    StratumResult (STRATUM_CALL *surface)(void*,uint64_t,uint32_t,char*,uint32_t);
} StratumWorldMaterialLinkFunctions;
#endif
