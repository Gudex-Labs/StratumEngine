#ifndef STRATUM_RENDER_DEMO_VIEWPORT_H
#define STRATUM_RENDER_DEMO_VIEWPORT_H
#include <stratum/render_demo_camera.h>
#define STRATUM_DEMO_VIEWPORT_ID "stratum.render.demo.viewport"
typedef struct StratumDemoViewport {
    uint32_t size;
    StratumDemoCamera camera;
    float up[3];
    float fov_degrees;
    uint32_t show_grid;
} StratumDemoViewport;
typedef struct StratumDemoViewportFunctions {
    StratumResult (STRATUM_CALL *frame)(void*,const StratumDemoFrame*,const StratumDemoViewport*,StratumRenderHandle*);
} StratumDemoViewportFunctions;
#endif
