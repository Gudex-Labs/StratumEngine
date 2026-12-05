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
typedef struct StratumDemoMaterialViewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,uint32_t material,const float* tint,const char* texture,const StratumDemoMaterialView*,uint64_t tag,StratumRenderHandle*);
} StratumDemoMaterialViewFunctions;
#define STRATUM_DEMO_GRAPH_VIEW_ID "stratum.render.demo.graph_view"
typedef struct StratumDemoGraphViewFunctions {
    StratumResult (STRATUM_CALL *render)(void*,uint32_t primitive,uint32_t material,const float* tint,const char* texture,const StratumDemoMaterialView*,const char* graph,uint32_t graph_size,uint64_t tag,StratumRenderHandle*);
} StratumDemoGraphViewFunctions;
#endif
