#include <stratum/core/module_sdk.hpp>
#include <stratum/counter.h>
#include <stratum/diagnostics.h>

#include <string>

namespace {
struct Counter {
    const StratumHostApi* host;
    uint64_t count{};
};

uint64_t read(const void* state) noexcept { return static_cast<const Counter*>(state)->count; }
constexpr StratumCounterFunctions functions{read};

StratumResult read_diagnostics(const Counter& self, StratumDiagnosticSnapshot& snapshot) noexcept {
    StratumService service{};
    service.size = sizeof(service);
    const auto result = self.host->query_service(
        self.host->context, STRATUM_DIAGNOSTICS_ID, STRATUM_DIAGNOSTICS_VERSION, &service);
    if (result != STRATUM_OK) return result;
    if (service.functions_size != sizeof(StratumDiagnosticsFunctions)) return STRATUM_INVALID;
    return static_cast<const StratumDiagnosticsFunctions*>(service.functions)->snapshot(service.context, &snapshot);
}

StratumResult init(void* instance) noexcept {
    auto& self = *static_cast<Counter*>(instance);
    const StratumService service{sizeof(service), STRATUM_COUNTER_VERSION, &functions, &self, sizeof(functions)};
    StratumToken token{};
    return self.host->register_service(self.host->context, STRATUM_COUNTER_ID, &service, &token);
}

StratumResult start(void* instance) noexcept {
    const auto& self = *static_cast<Counter*>(instance);
    StratumDiagnosticSnapshot snapshot{};
    snapshot.size = sizeof(snapshot);
    const auto result = read_diagnostics(self, snapshot);
    if (result == STRATUM_OK) {
        stratum::sdk::log(self.host, STRATUM_INFO, "Diagnostics v1 service resolved");
    }
    return result;
}

StratumResult tick(void* instance, const StratumTick* tick) noexcept {
    auto& self = *static_cast<Counter*>(instance);
    if (!tick || tick->size != sizeof(*tick) || tick->version != 1u) return STRATUM_INVALID;
    StratumDiagnosticSnapshot snapshot{};
    snapshot.size = sizeof(snapshot);
    const auto result = read_diagnostics(self, snapshot);
    if (result != STRATUM_OK) return result;
    if (snapshot.ticks != tick->index || self.count + 1 != tick->index) return STRATUM_FAILED;
    ++self.count;
    return STRATUM_OK;
}

void stop(void* instance) noexcept {
    const auto& self = *static_cast<Counter*>(instance);
    stratum::sdk::guard(self.host, [&] {
        const auto line = "Counter=" + std::to_string(self.count);
        stratum::sdk::log(self.host, STRATUM_INFO, line.c_str());
        return STRATUM_OK;
    });
}

void shutdown(void*) noexcept {}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi, StratumModuleApi* out) noexcept {
    if (abi != STRATUM_ABI_VERSION || !out || out->size != sizeof(*out)) return STRATUM_INVALID;
    *out = {sizeof(*out), STRATUM_ABI_VERSION, "stratum.sample.counter", "0.1.0", STRATUM_BUILD_CONFIG,
            stratum::sdk::create<Counter>, init, start, tick, stop, shutdown, stratum::sdk::destroy<Counter>};
    return STRATUM_OK;
}
