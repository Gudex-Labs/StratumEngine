#ifndef STRATUM_GL_WINDOW_H
#define STRATUM_GL_WINDOW_H
#include <stratum/core/abi.h>

#define STRATUM_GL_WINDOW_ID "stratum.platform.opengl"
#define STRATUM_GL_WINDOW_VERSION 1u
#define STRATUM_KEY_EVENT_ID "stratum.window.key"

typedef void (STRATUM_CALL *StratumGlProc)(void);

typedef struct StratumGlWindowOptions {
    uint32_t size;
    uint32_t version;
    const char* title;
    int32_t width;
    int32_t height;
    uint32_t debug_context;
} StratumGlWindowOptions;

typedef struct StratumDrawable {
    uint32_t size;
    int32_t width;
    int32_t height;
    float scale;
    uint32_t minimized;
    uint32_t focused;
} StratumDrawable;

typedef struct StratumWindowKey { uint32_t key; } StratumWindowKey;

typedef struct StratumGlWindowFunctions {
    StratumResult (STRATUM_CALL *acquire)(void*, const StratumGlWindowOptions*);
    StratumGlProc (STRATUM_CALL *proc)(void*, const char*);
    StratumResult (STRATUM_CALL *make_current)(void*);
    StratumResult (STRATUM_CALL *drawable)(void*, StratumDrawable*);
    StratumResult (STRATUM_CALL *swap_interval)(void*, int32_t requested, int32_t* actual);
    StratumResult (STRATUM_CALL *swap)(void*);
    StratumResult (STRATUM_CALL *show)(void*);
} StratumGlWindowFunctions;
#endif
