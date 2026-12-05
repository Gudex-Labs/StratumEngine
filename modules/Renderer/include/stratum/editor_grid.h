#ifndef STRATUM_EDITOR_GRID_H
#define STRATUM_EDITOR_GRID_H
#include <stratum/core/abi.h>
// Separate optional editor service; the renderer v1 function table is unchanged.
#define STRATUM_EDITOR_GRID_ID "stratum.renderer.editor_grid"
#define STRATUM_EDITOR_GRID_VERSION 1u
typedef struct StratumEditorGridDesc {
    uint32_t size,plane; // 0=XY, 1=XZ, 2=YZ; origin is always world zero
    float base_step;
    uint32_t orthographic;
} StratumEditorGridDesc;
// Optional size-tagged extension. Old 16-byte descriptors remain accepted.
// Set base.size=sizeof(StratumEditorGridDisplayDesc); render_scale is the
// ratio of scene-buffer pixels to physical output pixels (0 < scale <= 1).
typedef struct StratumEditorGridDisplayDesc {
    StratumEditorGridDesc base;
    float render_scale;
} StratumEditorGridDisplayDesc;
typedef struct StratumEditorGridFunctions {
    StratumResult (STRATUM_CALL *draw)(void*,const StratumEditorGridDesc*);
} StratumEditorGridFunctions;
#endif
