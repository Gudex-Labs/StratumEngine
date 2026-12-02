#ifndef STRATUM_COUNTER_H
#define STRATUM_COUNTER_H
#include <stratum/core/abi.h>

#define STRATUM_COUNTER_ID "stratum.counter"
#define STRATUM_COUNTER_VERSION 1u

typedef struct StratumCounterFunctions {
    uint64_t (STRATUM_CALL *read)(const void*);
} StratumCounterFunctions;
#endif
