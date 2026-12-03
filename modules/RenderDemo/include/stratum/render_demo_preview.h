#ifndef STRATUM_RENDER_DEMO_PREVIEW_H
#define STRATUM_RENDER_DEMO_PREVIEW_H
#include <stratum/render_demo.h>
#define STRATUM_DEMO_PREVIEW_ID "stratum.render.demo.preview"
typedef struct StratumDemoPreviewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,uint64_t tag,StratumRenderHandle*);
} StratumDemoPreviewFunctions;
#endif
