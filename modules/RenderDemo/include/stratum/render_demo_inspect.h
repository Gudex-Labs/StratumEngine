#ifndef STRATUM_RENDER_DEMO_INSPECT_H
#define STRATUM_RENDER_DEMO_INSPECT_H
#include <stratum/render_demo.h>
#define STRATUM_DEMO_INSPECT_ID "stratum.render.demo.inspect"
typedef struct StratumDemoObjectInfo {
    uint32_t size;
    char name[64];
    float model[16], tint[4];
    uint32_t textured, grid;
} StratumDemoObjectInfo;
typedef struct StratumDemoInspectFunctions {
    StratumResult (STRATUM_CALL *count)(void*,uint32_t*);
    StratumResult (STRATUM_CALL *object)(void*,uint32_t,StratumDemoObjectInfo*);
} StratumDemoInspectFunctions;
#endif
