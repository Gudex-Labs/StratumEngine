#ifndef STRATUM_RENDER_DEMO_PREVIEW_H
#define STRATUM_RENDER_DEMO_PREVIEW_H
#include <stratum/render_demo.h>
#define STRATUM_DEMO_PREVIEW_ID "stratum.render.demo.preview"
typedef struct StratumDemoPreviewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,uint64_t tag,StratumRenderHandle*);
} StratumDemoPreviewFunctions;
#define STRATUM_DEMO_MATERIAL_PREVIEW_ID "stratum.render.demo.material_preview"
#define STRATUM_DEMO_MATERIAL_PREVIEW_SIZE 192u
/* Independent native thumbnail target; existing preview ABI remains unchanged. */
typedef struct StratumDemoMaterialPreviewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,uint32_t material,const float* tint,const char* texture,uint64_t tag,StratumRenderHandle*);
} StratumDemoMaterialPreviewFunctions;
/* Camera-only extension; keeps existing preview service and target ABI intact. */
#define STRATUM_DEMO_MATERIAL_VIEW_ID "stratum.render.demo.material_view"
typedef struct StratumDemoMaterialView {
    uint32_t size;
    float yaw,pitch,distance,pan_x,pan_y,light_yaw,background;
} StratumDemoMaterialView;
/* Optional size-tagged extension for the MaterialX preview. */
typedef struct StratumDemoMaterialStudioView {
    StratumDemoMaterialView base;
    uint32_t stage;
} StratumDemoMaterialStudioView;
typedef struct StratumDemoMaterialViewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,uint32_t material,const float* tint,const char* texture,const StratumDemoMaterialView*,uint64_t tag,StratumRenderHandle*);
} StratumDemoMaterialViewFunctions;
/* Native-only preview of an upstream ShaderGen report. No browser shader input. */
#define STRATUM_DEMO_MX_PREVIEW_ID "stratum.render.demo.materialx_preview"
typedef struct StratumDemoMxPreviewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,const char* report,uint32_t bytes,
        const StratumDemoMaterialView*,uint64_t tag,StratumRenderHandle*,uint32_t* compiled);
} StratumDemoMxPreviewFunctions;
#define STRATUM_DEMO_ENVIRONMENT_ID "stratum.render.demo.environment"
typedef struct StratumDemoEnvironmentFunctions {
    StratumResult (STRATUM_CALL *set)(void*,const char* texture_id,float intensity,float yaw_degrees,uint32_t samples);
} StratumDemoEnvironmentFunctions;
#endif
