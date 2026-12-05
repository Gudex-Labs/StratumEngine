#ifndef STRATUM_GRAPH_PROGRAM_H
#define STRATUM_GRAPH_PROGRAM_H
#include <stratum/renderer.h>
#define STRATUM_GRAPH_PROGRAM_ID "stratum.graphics.graph_program"
#define STRATUM_GRAPH_PROGRAM_MAX_JSON 12000u
/* Optional native graphics extension. Graph bytes are validated JSON, never arbitrary GLSL.
   A batch starts before preparing any draws. Handles are borrowed through the end
   of that batch; clients must not destroy or retain them across batch boundaries. */
typedef struct StratumGraphProgramStats {uint32_t size,live;uint64_t compiled,hits,evictions,draws,failures;} StratumGraphProgramStats;
typedef struct StratumGraphProgramFunctions {
    StratumResult (STRATUM_CALL *begin_batch)(void*);
    StratumResult (STRATUM_CALL *get)(void*,const char*,uint32_t,uint32_t world_mapping,StratumRenderHandle*);
    StratumResult (STRATUM_CALL *stats)(void*,StratumGraphProgramStats*);
} StratumGraphProgramFunctions;
#endif
