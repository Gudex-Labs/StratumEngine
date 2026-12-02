#pragma once
#include <stratum/core/abi.h>
#define STRATUM_PROBE_SERVICE "stratum.extension.probe"
typedef struct ProbeFunctions {
    uint32_t (STRATUM_CALL *read)(const void*);
} ProbeFunctions;
