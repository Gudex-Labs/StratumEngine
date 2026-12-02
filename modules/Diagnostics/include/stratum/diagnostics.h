#ifndef STRATUM_DIAGNOSTICS_H
#define STRATUM_DIAGNOSTICS_H
#include <stratum/core/abi.h>

#define STRATUM_DIAGNOSTICS_ID "stratum.diagnostics"
#define STRATUM_DIAGNOSTICS_VERSION 1u

typedef struct StratumDiagnosticSnapshot {
    uint32_t size;
    uint32_t logical_processors;
    uint64_t physical_memory_bytes;
    uint64_t uptime_ns;
    uint64_t ticks;
} StratumDiagnosticSnapshot;

typedef struct StratumDiagnosticsFunctions {
    StratumResult (STRATUM_CALL *snapshot)(void*, StratumDiagnosticSnapshot*);
} StratumDiagnosticsFunctions;
#endif
