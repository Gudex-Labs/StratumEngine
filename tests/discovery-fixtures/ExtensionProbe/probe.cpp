#include "probe.h"
#include <stratum/core/module_sdk.hpp>
#include <string>

namespace {
struct Probe {
    const StratumHostApi* host;
    uint32_t value{100};
};
uint32_t read(const void* context) noexcept { return static_cast<const Probe*>(context)->value; }
constexpr ProbeFunctions functions{read};

StratumResult init(void* instance) noexcept {
    auto& probe = *static_cast<Probe*>(instance);
    StratumService provided{sizeof(provided), 1, &functions, &probe, sizeof(functions)};
    StratumToken token{};
    return probe.host->register_service(probe.host->context, STRATUM_PROBE_SERVICE, &provided, &token);
}
StratumResult start(void*) noexcept { return STRATUM_OK; }
StratumResult tick(void* instance, const StratumTick* frame) noexcept {
    auto& probe = *static_cast<Probe*>(instance);
    if (!frame || frame->size != sizeof(*frame) || frame->version != 1) return STRATUM_INVALID;
    return stratum::sdk::guard(probe.host, [&] {
        ++probe.value;
        const auto message = "Extension probe tick=" + std::to_string(frame->index);
        stratum::sdk::log(probe.host, STRATUM_INFO, message.c_str());
        return STRATUM_OK;
    });
}
void cleanup(void*) noexcept {}
}

extern "C" STRATUM_EXPORT StratumResult STRATUM_CALL
StratumQueryModule(uint32_t abi, StratumModuleApi* out) noexcept {
    if (abi != STRATUM_ABI_VERSION || !out || out->size != sizeof(*out)) return STRATUM_INVALID;
    *out = {sizeof(*out), STRATUM_ABI_VERSION, "stratum.fixture.extension", "0.1.0", STRATUM_BUILD_CONFIG,
            stratum::sdk::create<Probe>, init, start, tick, cleanup, cleanup, stratum::sdk::destroy<Probe>};
    return STRATUM_OK;
}
