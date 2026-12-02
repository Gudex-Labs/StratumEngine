#ifndef STRATUM_RENDER_DEMO_H
#define STRATUM_RENDER_DEMO_H
#include <stratum/renderer.h>
#define STRATUM_RENDER_DEMO_ID "stratum.render.demo"

typedef struct StratumDemoFrame {
    uint32_t size, width, height, display_width, display_height, mode, orthographic, stress;
    uint64_t tag;
} StratumDemoFrame;

typedef struct StratumRenderDemoFunctions {
    StratumResult (STRATUM_CALL *frame)(void*,const StratumDemoFrame*,StratumRenderHandle*);
} StratumRenderDemoFunctions;
#endif
