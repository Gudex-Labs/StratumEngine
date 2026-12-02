#pragma once

#include <stratum/core/abi.h>
#include <exception>
#include <memory>

namespace stratum::sdk {
inline void log(const StratumHostApi* host, uint32_t level, const char* message) noexcept {
    host->log(host->context, level, message);
}

template<class Callback>
StratumResult guard(const StratumHostApi* host, Callback callback) noexcept {
    try {
        return callback();
    } catch (const std::exception& error) {
        if (host) log(host, STRATUM_ERROR, error.what());
    } catch (...) {
        if (host) log(host, STRATUM_ERROR, "Unknown module exception");
    }
    return STRATUM_FAILED;
}

template<class Instance>
StratumResult STRATUM_CALL create(const StratumHostApi* host, void** output) noexcept {
    if (!host || host->size != sizeof(*host) || host->abi_version != STRATUM_ABI_VERSION || !output) {
        return STRATUM_INVALID;
    }
    *output = nullptr;
    return guard(host, [&] {
        *output = new Instance{host};
        return STRATUM_OK;
    });
}

template<class Instance>
void STRATUM_CALL destroy(void* instance) noexcept {
    delete static_cast<Instance*>(instance);
}
}
