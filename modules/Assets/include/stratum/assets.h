#ifndef STRATUM_ASSETS_H
#define STRATUM_ASSETS_H
#include <stratum/core/abi.h>
#define STRATUM_ASSETS_ID "stratum.assets"
#define STRATUM_ASSETS_VERSION 1u
typedef StratumResult (STRATUM_CALL *StratumAssetReply)(void*,const char*,uint32_t);
typedef struct StratumAssetsFunctions {
    StratumResult (STRATUM_CALL *request)(void*,const char*,uint32_t,StratumAssetReply,void*);
} StratumAssetsFunctions;
#endif
