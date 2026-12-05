#ifndef STRATUM_RENDER_PIPELINE_H
#define STRATUM_RENDER_PIPELINE_H
#include <stratum/renderer.h>
#define STRATUM_RENDER_PIPELINE_ID "stratum.renderer.pipeline"
#define STRATUM_RENDER_PIPELINE_VERSION 1u
// Separate service: the existing Renderer v1 ABI remains unchanged.
enum { STRATUM_AA_OFF=0, STRATUM_AA_FXAA=1, STRATUM_AA_MSAA2=2, STRATUM_AA_MSAA4=4 };
typedef struct StratumPipelineOptions { uint32_t size, aa; float exposure_ev; } StratumPipelineOptions;
typedef struct StratumPipelineInfo { uint32_t size, requested_aa, active_aa, samples; float exposure_ev; } StratumPipelineInfo;
typedef struct StratumRenderPipelineFunctions {
    StratumResult (STRATUM_CALL *configure)(void*, const StratumPipelineOptions*);
    StratumResult (STRATUM_CALL *info)(void*, StratumPipelineInfo*);
} StratumRenderPipelineFunctions;
#endif
