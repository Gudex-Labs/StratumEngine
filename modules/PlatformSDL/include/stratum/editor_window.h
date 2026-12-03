#ifndef STRATUM_EDITOR_WINDOW_H
#define STRATUM_EDITOR_WINDOW_H
#include <stratum/core/abi.h>
#define STRATUM_EDITOR_WINDOW_ID "stratum.platform.editor_window"
// Borrowed HWND, valid on the owner thread until PlatformSDL stops. No SDL pointer escapes.
typedef struct StratumEditorWindowFunctions {
    StratumResult (STRATUM_CALL *native_handle)(void*, uintptr_t*);
} StratumEditorWindowFunctions;
#endif
