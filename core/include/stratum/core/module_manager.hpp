#pragma once

#include <stratum/core/foundation.hpp>
#include <memory>

namespace stratum {
struct ModuleResources {
    size_t services;
    size_t subscriptions;
    size_t tasks;
};

class ModuleManager {
public:
    ModuleManager(Logger& log, uint32_t workers, std::function<void()> stop_request,
                  const Clock& clock);
    ~ModuleManager();
    ModuleManager(const ModuleManager&) = delete;
    ModuleManager& operator=(const ModuleManager&) = delete;

    void start(const fs::path& directory, Profile profile);
    void tick(uint64_t index, uint64_t step_ns);
    void stop() noexcept;

    // Borrow for the current host callback, on the main thread.
    StratumResult query(std::string_view id, uint32_t version, StratumService& out) const;
    StratumToken subscribe(std::string_view id, uint32_t version, uint32_t payload_size,
                           StratumEventFn callback, void* context);
    void unsubscribe(StratumToken token);
    ModuleResources resources() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
