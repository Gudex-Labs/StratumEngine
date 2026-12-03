#ifndef STRATUM_VIEWPORT_TEXTURE_H
#define STRATUM_VIEWPORT_TEXTURE_H
#include <stratum/renderer.h>
#define STRATUM_VIEWPORT_TEXTURE_ID "stratum.renderer.viewport_texture"
// Borrowed GL_RGBA8 view of the target's sRGB storage; read-only, owner thread,
// valid until resize/destroy/stop. UI must acquire after each offscreen submission.
typedef struct StratumViewportTextureFunctions {
    StratumResult (STRATUM_CALL *texture)(void*, StratumRenderHandle, uint32_t*);
} StratumViewportTextureFunctions;
#endif
