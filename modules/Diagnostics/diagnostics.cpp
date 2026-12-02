#include <stratum/core/module_sdk.hpp>
#include <stratum/diagnostics.h>

#include <Windows.h>
#include <string>
#include <thread>

namespace {
struct Diagnostics {
    const StratumHostApi* host;
    uint64_t ticks{};
    uint64_t memory{};
    uint32_t processors{};
};

StratumResult snapshot(void* instance, StratumDiagnosticSnapshot* out) noexcept {
    if (!instance || !out || out->size != sizeof(*out)) return STRATUM_INVALID;
    const auto& self = *static_cast<Diagnostics*>(instance);
    *out = {sizeof(*out), self.processors, self.memory, self.host->uptime_ns(self.host->context), self.ticks};
    return STRATUM_OK;
}

constexpr StratumDiagnosticsFunctions functions{snapshot};

StratumResult init(void* instance) noexcept {
    auto& self = *static_cast<Diagnostics*>(instance);
    self.processors = std::thread::hardware_concurrency();
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) self.memory = memory.ullTotalPhys;
    const StratumService service{sizeof(StratumService), STRATUM_DIAGNOSTICS_VERSION, &functions,
                                  &self, sizeof(functions)};
    StratumToken token{};
    return self.host->register_service(self.host->context, STRATUM_DIAGNOSTICS_ID, &service, &token);
}

StratumResult start(void* instance) noexcept {
    const auto& self = *static_cast<Diagnostics*>(instance);
    return stratum::sdk::guard(self.host, [&] {
        const auto detail = std::string("Windows x64 ") + STRATUM_BUILD_CONFIG +
            " hardware_threads=" + (self.processors ? std::to_string(self.processors) : "unavailable") +
            " RAM_bytes=" + (self.memory ? std::to_string(self.memory) : "unavailable") +
            " GPU=unavailable driver=unavailable";
        stratum::sdk::log(self.host, STRATUM_INFO, detail.c_str());
        return STRATUM_OK;
    });
}

StratumResult tick(void* instance, const StratumTick* tick) noexcept {
    if (!tick || tick->size != sizeof(*tick) || tick->version != 1u) return STRATUM_INVALID;
    static_cast<Diagnostics*>(instance)->ticks = tick->index;
    return STRATUM_OK;
}

void stop(void* instance) noexcept {
    const auto& self = *static_cast<Diagnostics*>(instance);
    stratum::sdk::guard(self.host, [&] {
        const auto detail = "ticks=" + std::to_string(self.ticks) +
            " uptime_ns=" + std::to_string(self.host->uptime_ns(self.host->context));
        stratum::sdk::log(self.host, STRATUM_INFO, detail.c_str());
        return STRATUM_OK;
    });
}

void shutdown(void*) noexcept {}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi, StratumModuleApi* out) noexcept {
    if (abi != STRATUM_ABI_VERSION || !out || out->size != sizeof(*out)) return STRATUM_INVALID;
    *out = {sizeof(*out), STRATUM_ABI_VERSION, STRATUM_DIAGNOSTICS_ID, "0.1.0", STRATUM_BUILD_CONFIG,
            stratum::sdk::create<Diagnostics>, init, start, tick, stop, shutdown,
            stratum::sdk::destroy<Diagnostics>};
    return STRATUM_OK;
}
