#ifndef STRATUM_MATERIAL_ASSET_SERVICE_H
#define STRATUM_MATERIAL_ASSET_SERVICE_H
#include <stratum/core/abi.h>
#define STRATUM_MATERIAL_ASSET_SERVICE_ID "stratum.assets.material"
/* Compiled material value, independent of the graph's representation. */
typedef struct StratumMaterialValue { uint32_t preset; float tint[4]; char texture[64]; } StratumMaterialValue;
typedef struct StratumMaterialAssetFunctions {
    uint64_t (STRATUM_CALL *revision)(void*);
    StratumResult (STRATUM_CALL *get)(void*,const char*,StratumMaterialValue*);
} StratumMaterialAssetFunctions;
#define STRATUM_MATERIAL_GRAPH_ASSET_ID "stratum.assets.material_graph"
typedef StratumResult (STRATUM_CALL *StratumMaterialGraphReply)(void*,const char*,uint32_t);
typedef struct StratumMaterialGraphAssetFunctions {
    StratumResult (STRATUM_CALL *get)(void*,const char*,StratumMaterialGraphReply,void*);
} StratumMaterialGraphAssetFunctions;
#endif
