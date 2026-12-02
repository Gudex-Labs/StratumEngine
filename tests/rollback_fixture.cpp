#include <stratum/core/module_sdk.hpp>

#include <atomic>
#include <chrono>
#include <thread>

#ifndef FIXTURE_NoEntry
namespace {
constexpr char id[] = "stratum.fixture.failure";
constexpr char service_id[] = "stratum.fixture.service";
constexpr char event_id[] = "stratum.fixture.event";

struct State {
    const StratumHostApi* host;
    std::atomic_bool entered{};
    std::atomic_bool completed{};
};

StratumResult callback(void*, const StratumEvent*) noexcept { return STRATUM_OK; }
uint32_t service_read(void*) noexcept { return 19; }
constexpr auto service_functions = &service_read;

StratumResult active_task(void* context, StratumCancelFn cancelled, const void* signal) noexcept {
    auto& self = *static_cast<State*>(context);
    self.entered.store(true);
    while (!cancelled(signal)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    self.completed.store(true);
    return STRATUM_OK;
}

StratumResult queued_task(void* context, StratumCancelFn, const void*) noexcept {
    const auto& self = *static_cast<State*>(context);
    stratum::sdk::log(self.host, STRATUM_ERROR, "Queued callback ran unexpectedly");
    return STRATUM_FAILED;
}

StratumResult prepare_failure(State& self) noexcept {
    const auto& host = *self.host;
    if (host.submit_task(host.context, active_task, &self) != STRATUM_OK) return STRATUM_INVALID;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!self.entered.load() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!self.entered.load() || host.submit_task(host.context, queued_task, &self) != STRATUM_OK) {
        return STRATUM_INVALID;
    }
    stratum::sdk::log(self.host, STRATUM_INFO, "Injected failure with a running task and a queued task");
    return STRATUM_FAILED;
}

StratumResult initialize(void* instance) noexcept {
    auto& self = *static_cast<State*>(instance);
    const auto& host = *self.host;
    const StratumService service{sizeof(service), 1u, &service_functions, &self, sizeof(service_functions)};
    StratumToken token{};
    if (host.register_service(host.context, service_id, &service, &token) != STRATUM_OK ||
        host.register_service(host.context, service_id, &service, &token) != STRATUM_CONFLICT ||
        host.subscribe(host.context, event_id, 1u, 0u, callback, &self, &token) != STRATUM_OK) {
        return STRATUM_INVALID;
    }
#if defined(FIXTURE_InitFailure)
    return prepare_failure(self);
#else
    return STRATUM_OK;
#endif
}

StratumResult start(void* instance) noexcept {
    return prepare_failure(*static_cast<State*>(instance));
}

void stop(void*) noexcept {}
void shutdown(void* instance) noexcept {
    const auto& self = *static_cast<State*>(instance);
    if (self.completed.load()) stratum::sdk::log(self.host, STRATUM_INFO, "Task drained before Shutdown");
}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi, StratumModuleApi* out) noexcept {
    if (abi != STRATUM_ABI_VERSION || !out || out->size != sizeof(*out)) return STRATUM_INVALID;
#if defined(FIXTURE_BadAbi)
    constexpr uint32_t reported_version = STRATUM_ABI_VERSION + 1;
#else
    constexpr uint32_t reported_version = STRATUM_ABI_VERSION;
#endif
    *out = {sizeof(*out), reported_version, id, "0.1.0", STRATUM_BUILD_CONFIG,
            stratum::sdk::create<State>, initialize, start, nullptr, stop, shutdown,
            stratum::sdk::destroy<State>};
    return STRATUM_OK;
}
#else
// A loadable PE DLL with no Stratum export.
extern "C" int fixture_no_entry() { return 1; }
#endif
