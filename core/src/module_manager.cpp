#include <stratum/core/module_manager.hpp>

#include "../platform/library.hpp"
#include "services.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace stratum {
using detail::Owner;

struct ModuleManager::Impl {
    enum class Stage { empty, loaded, created, initializing, ready, starting, started, retiring };
    enum class State { initial, booting, running, retiring, stopped };

    struct Item {
        Impl& manager;
        Manifest manifest;
        Owner owner;
        detail::Library library;
        StratumModuleApi api{};
        StratumHostApi host{};
        void* instance{};
        Stage stage{Stage::empty};

        Item(Impl& impl, Manifest description, Owner handle)
            : manager(impl), manifest(std::move(description)), owner(handle) {}
    };

    Logger& log;
    const std::thread::id main_thread{std::this_thread::get_id()};
    std::function<void()> request_stop;
    const Clock& clock;
    const Nanoseconds start_time;
    detail::Registry services;
    detail::Events events;
    detail::Executor tasks;
    std::vector<std::unique_ptr<Item>> items;
    State state{State::initial};

    Impl(Logger& logger, uint32_t workers, std::function<void()> request, const Clock& time)
        : log(logger), request_stop(std::move(request)), clock(time), start_time(time.now()),
          tasks(workers, 128, log) {}

    bool on_main() const { return main_thread == std::this_thread::get_id(); }

    void safe_log(Level level, std::string_view category, std::string_view message) noexcept {
        try { log.write(level, category, message); }
        catch (...) {
            try { std::cerr << "Stratum logger failed (" << category << ")\n"; }
            catch (...) {}
        }
    }

    template<class Callback>
    static StratumResult from_module(void* context, Callback callback) noexcept {
        if (!context) return STRATUM_INVALID;
        auto& item = *static_cast<Item*>(context);
        if (!item.manager.on_main()) return STRATUM_WRONG_STATE;
        try { return callback(item, item.manager); }
        catch (...) { return STRATUM_FAILED; }
    }

    static bool live(const Item& item) {
        return item.stage == Stage::initializing || item.stage == Stage::starting ||
               item.stage == Stage::started;
    }

    static StratumHostApi host_api(Item& item) {
        return {
            sizeof(StratumHostApi), STRATUM_ABI_VERSION, &item,
            [](void* context, uint32_t level, const char* message) noexcept {
                if (!context || level > STRATUM_FATAL || !message) return;
                const auto& module = *static_cast<Item*>(context);
                module.manager.safe_log(static_cast<Level>(level), module.manifest.id, message);
            },
            [](void* context, const char* id, const StratumService* service, StratumToken* token) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (module.stage != Stage::initializing) return STRATUM_WRONG_STATE;
                    if (!id || !service || service->size != sizeof(*service) || !token) return STRATUM_INVALID;
                    const auto declared = std::ranges::any_of(module.manifest.provides, [&](const auto& row) {
                        return row.id == id && row.version == service->version;
                    });
                    if (!declared) return STRATUM_INVALID;
                    const auto result = self.services.add(module.owner, id, *service, *token);
                    if (result == STRATUM_CONFLICT) self.safe_log(Level::error, module.manifest.id,
                                                                  "Service registration conflict");
                    return result;
                });
            },
            [](void* context, StratumToken token) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (module.stage != Stage::initializing) return STRATUM_WRONG_STATE;
                    return self.services.remove(module.owner, token);
                });
            },
            [](void* context, const char* id, uint32_t version, StratumService* out) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (!live(module)) return STRATUM_WRONG_STATE;
                    if (!id || !out) return STRATUM_INVALID;
                    return self.services.query(id, version, *out, [&](Owner owner) {
                        const auto& provider = *self.items.at(static_cast<size_t>(owner - 1));
                        return std::ranges::any_of(module.manifest.dependencies, [&](const Dependency& dep) {
                            return dep.id == provider.manifest.id;
                        });
                    });
                });
            },
            [](void* context, const char* id, uint32_t version, uint32_t size, StratumEventFn callback,
               void* user, StratumToken* token) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (!live(module)) return STRATUM_WRONG_STATE;
                    if (!id || !token) return STRATUM_INVALID;
                    return self.events.subscribe(module.owner, id, version, size, callback, user, *token);
                });
            },
            [](void* context, StratumToken token) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (!live(module)) return STRATUM_WRONG_STATE;
                    return self.events.unsubscribe(module.owner, token);
                });
            },
            [](void* context, const StratumEvent* event) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (self.state != State::running || module.stage != Stage::started) return STRATUM_WRONG_STATE;
                    if (!event) return STRATUM_INVALID;
                    return self.events.publish(*event);
                });
            },
            [](void* context, StratumTaskFn callback, void* user) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (!live(module)) return STRATUM_WRONG_STATE;
                    return self.tasks.submit(module.owner, callback, user);
                });
            },
            [](void* context) noexcept {
                return from_module(context, [&](Item& module, Impl& self) -> StratumResult {
                    if (!live(module) || !self.request_stop) return STRATUM_WRONG_STATE;
                    self.request_stop();
                    return STRATUM_OK;
                });
            },
            [](void* context) noexcept -> uint64_t {
                if (!context) return 0;
                const auto& self = static_cast<Item*>(context)->manager;
                try {
                    return static_cast<uint64_t>(std::max(Nanoseconds{}, self.clock.now() - self.start_time).count());
                } catch (...) { return 0; }
            }
        };
    }

    template<class Callback>
    static void require(Item& item, std::string_view phase, Callback callback) {
        const auto operation = item.manifest.id + " " + std::string(phase);
        StratumResult result{};
        try { result = callback(); }
        catch (...) { throw std::runtime_error(operation + ": exception crossed the module ABI"); }
        if (result != STRATUM_OK) {
            throw std::runtime_error(operation + " failed (result " + std::to_string(result) + ")");
        }
    }

    void phase(const Item& item, std::string_view action) noexcept {
        safe_log(Level::debug, item.manifest.id, action);
    }

    void load(Item& item, const fs::path& root) {
        phase(item, "Load");
        try {
            item.library.open(root, item.manifest.library);
            item.stage = Stage::loaded;
            const auto query = item.library.query();
            item.api.size = sizeof(item.api);
            require(item, "Query (ABI mismatch or rejected table)", [&] {
                return query(STRATUM_ABI_VERSION, &item.api);
            });
            const auto& api = item.api;
            if (api.size != sizeof(api) || api.abi_version != STRATUM_ABI_VERSION ||
                !api.id || !api.version || !api.build_config || !api.create || !api.destroy ||
                !api.initialize || !api.start || !api.stop || !api.shutdown) {
                throw std::runtime_error("Invalid module ABI table");
            }
            if (item.manifest.id != api.id || item.manifest.version != api.version ||
                build_config != api.build_config) {
                throw std::runtime_error("Manifest/DLL ID, version or build configuration mismatch");
            }
        } catch (const std::exception& e) {
            throw std::runtime_error(item.manifest.id + " Load: " + e.what());
        }
    }

    void start(const fs::path& directory, Profile profile) {
        if (!on_main() || state != State::initial) throw std::logic_error("Module session cannot be started");
        state = State::booting;
        try {
            if (!directory.is_absolute()) throw std::invalid_argument("Module root must be absolute");
            const auto root = fs::canonical(directory);
            auto plan = load_plan(root, profile);
            for (auto& manifest : plan) {
                const auto owner = static_cast<Owner>(items.size() + 1);
                items.push_back(std::make_unique<Item>(*this, std::move(manifest), owner));
                tasks.add_owner(owner);
            }
            for (auto& item : items) load(*item, root);
            for (auto& pointer : items) {
                auto& item = *pointer;
                phase(item, "Create");
                item.host = host_api(item);
                require(item, "Create", [&] {
                    const auto status = item.api.create(&item.host, &item.instance);
                    return status == STRATUM_OK && !item.instance ? STRATUM_INVALID : status;
                });
                item.stage = Stage::created;
            }
            for (auto& pointer : items) {
                auto& item = *pointer;
                phase(item, "Initialize");
                item.stage = Stage::initializing;
                require(item, "Initialize", [&] { return item.api.initialize(item.instance); });
                for (const auto& service : item.manifest.provides) {
                    if (!services.contains(item.owner, service)) {
                        throw std::runtime_error(item.manifest.id + " did not register " + service.id);
                    }
                }
                services.activate(item.owner);
                item.stage = Stage::ready;
            }
            for (auto& pointer : items) {
                auto& item = *pointer;
                phase(item, "Start");
                item.stage = Stage::starting;
                require(item, "Start", [&] { return item.api.start(item.instance); });
                item.stage = Stage::started;
                log.write(Level::info, item.manifest.id, "Started " + item.manifest.version);
            }
            state = State::running;
        } catch (...) {
            stop();
            throw;
        }
    }

    void stop() noexcept {
        if (state == State::stopped) return;
        if (!on_main()) std::terminate();
        state = State::retiring;
        tasks.stop();
        events.remove_owner(0);
        for (auto it = items.rbegin(); it != items.rend(); ++it) {
            auto& item = **it;
            services.remove_owner(item.owner);
            events.remove_owner(item.owner);

            const auto stage = item.stage;
            item.stage = Stage::retiring;
            const auto clean = [&](std::string_view action, auto callback) noexcept {
                phase(item, action);
                try { callback(item.instance); }
                catch (...) { safe_log(Level::error, item.manifest.id, "Cleanup callback crossed ABI"); }
            };
            if (stage >= Stage::starting) clean("Stop", item.api.stop);
            if (stage >= Stage::initializing) clean("Shutdown", item.api.shutdown);
            if (item.instance) clean("Destroy", item.api.destroy);

            if (stage >= Stage::loaded) {
                phase(item, "Unload");
                item.library.close();
            }
        }
        items.clear();
        state = State::stopped;
    }
};

ModuleManager::ModuleManager(Logger& log, uint32_t workers, std::function<void()> stop, const Clock& clock)
    : impl_(std::make_unique<Impl>(log, workers, std::move(stop), clock)) {}

ModuleManager::~ModuleManager() { impl_->stop(); }

void ModuleManager::start(const fs::path& directory, Profile profile) { impl_->start(directory, profile); }
void ModuleManager::stop() noexcept { impl_->stop(); }

void ModuleManager::tick(uint64_t index, uint64_t step_ns) {
    if (!impl_->on_main() || impl_->state != Impl::State::running) {
        throw std::logic_error("Tick requested outside the running module session");
    }
    const StratumTick tick{sizeof(tick), 1u, index, step_ns};
    for (auto& item : impl_->items) {
        if (item->api.tick) {
            impl_->phase(*item, "Tick");
            Impl::require(*item, "Tick", [&] { return item->api.tick(item->instance, &tick); });
        }
    }
}

StratumResult ModuleManager::query(std::string_view id, uint32_t version, StratumService& out) const {
    if (!impl_->on_main() || impl_->state != Impl::State::running) return STRATUM_WRONG_STATE;
    return impl_->services.query(id, version, out, [](Owner) { return true; });
}

StratumToken ModuleManager::subscribe(std::string_view id, uint32_t version, uint32_t payload_size,
                                      StratumEventFn callback, void* context) {
    StratumToken token{};
    if (!impl_->on_main() || impl_->state != Impl::State::running ||
        impl_->events.subscribe(0, id, version, payload_size, callback, context, token) != STRATUM_OK) {
        throw std::logic_error("Host event subscription failed");
    }
    return token;
}

void ModuleManager::unsubscribe(StratumToken token) {
    if (!impl_->on_main() || impl_->state != Impl::State::running ||
        impl_->events.unsubscribe(0, token) != STRATUM_OK) {
        throw std::logic_error("Host event unsubscription failed");
    }
}

ModuleResources ModuleManager::resources() const {
    if (!impl_->on_main()) throw std::logic_error("Resources are main-thread only");
    return {impl_->services.size(), impl_->events.size(), impl_->tasks.pending()};
}
}
