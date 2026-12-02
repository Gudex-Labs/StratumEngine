#ifndef STRATUM_CORE_ABI_H
#define STRATUM_CORE_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define STRATUM_ABI_VERSION 1u
#define STRATUM_CALL __cdecl
#define STRATUM_EXPORT __declspec(dllexport)

typedef int32_t StratumResult;
enum {
    STRATUM_OK = 0,
    STRATUM_INVALID = 1,
    STRATUM_NOT_FOUND = 2,
    STRATUM_CONFLICT = 3,
    STRATUM_WRONG_STATE = 4,
    STRATUM_FAILED = 5,
    STRATUM_BUSY = 6
};

enum { STRATUM_TRACE, STRATUM_DEBUG, STRATUM_INFO, STRATUM_WARN, STRATUM_ERROR, STRATUM_FATAL };

typedef uint64_t StratumToken;
typedef struct StratumService {
    uint32_t size;
    uint32_t version;
    const void* functions;
    void* context;
    uint32_t functions_size;
} StratumService;

typedef struct StratumEvent {
    uint32_t size;
    uint32_t version;
    const char* id;
    const void* payload;
    uint32_t payload_size;
} StratumEvent;

typedef StratumResult (STRATUM_CALL *StratumEventFn)(void*, const StratumEvent*);
typedef uint32_t (STRATUM_CALL *StratumCancelFn)(const void*);
typedef StratumResult (STRATUM_CALL *StratumTaskFn)(void*, StratumCancelFn, const void*);

typedef struct StratumHostApi {
    uint32_t size;
    uint32_t abi_version;
    void* context;
    void (STRATUM_CALL *log)(void*, uint32_t, const char*);
    StratumResult (STRATUM_CALL *register_service)(void*, const char*, const StratumService*, StratumToken*);
    StratumResult (STRATUM_CALL *unregister_service)(void*, StratumToken);
    StratumResult (STRATUM_CALL *query_service)(void*, const char*, uint32_t, StratumService*);
    StratumResult (STRATUM_CALL *subscribe)(void*, const char*, uint32_t, uint32_t,
                                          StratumEventFn, void*, StratumToken*);
    StratumResult (STRATUM_CALL *unsubscribe)(void*, StratumToken);
    StratumResult (STRATUM_CALL *publish)(void*, const StratumEvent*);
    StratumResult (STRATUM_CALL *submit_task)(void*, StratumTaskFn, void*);
    StratumResult (STRATUM_CALL *request_stop)(void*);
    uint64_t (STRATUM_CALL *uptime_ns)(void*);
} StratumHostApi;

typedef struct StratumTick {
    uint32_t size;
    uint32_t version;
    uint64_t index;
    uint64_t step_ns;
} StratumTick;

typedef struct StratumModuleApi {
    uint32_t size;
    uint32_t abi_version;
    const char* id;
    const char* version;
    const char* build_config;
    StratumResult (STRATUM_CALL *create)(const StratumHostApi*, void**);
    StratumResult (STRATUM_CALL *initialize)(void*);
    StratumResult (STRATUM_CALL *start)(void*);
    StratumResult (STRATUM_CALL *tick)(void*, const StratumTick*);
    void (STRATUM_CALL *stop)(void*);
    void (STRATUM_CALL *shutdown)(void*);
    void (STRATUM_CALL *destroy)(void*);
} StratumModuleApi;

#define STRATUM_QUERY_SYMBOL "StratumQueryModule"
typedef StratumResult (STRATUM_CALL *StratumQueryModuleFn)(uint32_t, StratumModuleApi*);

#ifdef __cplusplus
}
#endif
#endif
