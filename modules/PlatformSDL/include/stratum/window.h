#ifndef STRATUM_WINDOW_H
#define STRATUM_WINDOW_H
#include <stratum/core/abi.h>

#define STRATUM_WINDOW_ID "stratum.platform.window"
#define STRATUM_WINDOW_EVENT_ID "stratum.window.changed"
#define STRATUM_WINDOW_VERSION 1u

enum {
    STRATUM_WINDOW_RESIZED = 1,
    STRATUM_WINDOW_DPI_CHANGED,
    STRATUM_WINDOW_MINIMIZED,
    STRATUM_WINDOW_RESTORED,
    STRATUM_WINDOW_CLOSE
};

typedef struct StratumWindowOptions {
    uint32_t size;
    const char* title;
    int32_t width;
    int32_t height;
    int32_t min_width;
    int32_t min_height;
} StratumWindowOptions;

typedef struct StratumWindowEvent {
    uint32_t kind;
    int32_t width;
    int32_t height;
    int32_t pixel_width;
    int32_t pixel_height;
    float scale;
} StratumWindowEvent;

typedef struct StratumWindowFunctions {
    StratumResult (STRATUM_CALL *create_window)(void*, const StratumWindowOptions*, StratumWindowEvent*);
    StratumResult (STRATUM_CALL *pump)(void*);
    void (STRATUM_CALL *destroy_window)(void*);
} StratumWindowFunctions;
#endif
