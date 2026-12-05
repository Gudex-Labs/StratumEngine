#ifndef STRATUM_EDITOR_LIGHTING_H
#define STRATUM_EDITOR_LIGHTING_H
#include <stratum/renderer.h>
#define STRATUM_EDITOR_LIGHTING_ID "stratum.renderer.editor_lighting"
#define STRATUM_EDITOR_LIGHTING_VERSION 1u
// Editor-only lighting: never mutates the world or existing Renderer ABI.
typedef struct StratumEditorLightingOptions { uint32_t size, enabled, shadow_size, sky; } StratumEditorLightingOptions;
typedef struct StratumEditorLightingInfo { uint32_t size, enabled, shadow_size, sky, shadow_draws; } StratumEditorLightingInfo;
typedef struct StratumEditorLightingFunctions {
    StratumResult (STRATUM_CALL *configure)(void*,const StratumEditorLightingOptions*);
    StratumResult (STRATUM_CALL *prepare)(void*,const StratumRenderFrame*,const float*,uint32_t,const StratumDraw*,uint32_t);
    StratumResult (STRATUM_CALL *info)(void*,StratumEditorLightingInfo*);
} StratumEditorLightingFunctions;
#endif
