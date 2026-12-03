#ifndef STRATUM_RENDER_DEMO_CAMERA_H
#define STRATUM_RENDER_DEMO_CAMERA_H
#include <stratum/render_demo.h>
#define STRATUM_DEMO_CAMERA_ID "stratum.render.demo.camera"
typedef struct StratumDemoCamera {
    uint32_t size;
    float eye[3], target[3], ortho_half_height;
} StratumDemoCamera;
typedef struct StratumDemoCameraFunctions {
    StratumResult (STRATUM_CALL *frame)(void*,const StratumDemoFrame*,const StratumDemoCamera*,StratumRenderHandle*);
} StratumDemoCameraFunctions;
#endif
