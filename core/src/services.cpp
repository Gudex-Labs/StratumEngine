#include "services.hpp"

#include <algorithm>

namespace stratum::detail {
StratumResult Registry::add(Owner owner, std::string_view id, const StratumService& service,
                            StratumToken& token) {
    if (!valid_id(id) || service.size != sizeof(service) || !service.version ||
        !service.functions || !service.functions_size) return STRATUM_INVALID;
    if (!records_.try_emplace({std::string(id), service.version}, Record{owner, next_, service}).second) {
        return STRATUM_CONFLICT;
    }
    token = next_++;
    return STRATUM_OK;
}

StratumResult Registry::remove(Owner owner, StratumToken token) {
    const auto it = std::ranges::find_if(records_, [&](const auto& pair) {
        return pair.second.owner == owner && pair.second.token == token;
    });
    if (it == records_.end()) return STRATUM_NOT_FOUND;
    if (it->second.active) return STRATUM_WRONG_STATE;
    records_.erase(it);
    return STRATUM_OK;
}

bool Registry::contains(Owner owner, const ServiceDeclaration& declaration) const {
    const auto it = records_.find({declaration.id, declaration.version});
    return it != records_.end() && it->second.owner == owner;
}

void Registry::activate(Owner owner) {
    for (auto& [key, record] : records_) if (record.owner == owner) record.active = true;
}

void Registry::remove_owner(Owner owner) {
    std::erase_if(records_, [&](const auto& pair) { return pair.second.owner == owner; });
}

StratumResult Registry::query(std::string_view id, uint32_t version, StratumService& out,
                              const Ownership& allowed) const {
    if (!valid_id(id) || !version || out.size != sizeof(out)) return STRATUM_INVALID;
    out = {};
    out.size = sizeof(out);
    const auto it = records_.find({std::string(id), version});
    if (it == records_.end() || !it->second.active || !allowed(it->second.owner)) return STRATUM_NOT_FOUND;
    out = it->second.service;
    return STRATUM_OK;
}

StratumResult Events::subscribe(Owner owner, std::string_view id, uint32_t version,
                               uint32_t payload_size, StratumEventFn callback,
                               void* context, StratumToken& token) {
    if (dispatching_) return STRATUM_WRONG_STATE;
    if (!valid_id(id) || !version || !callback || payload_size > 65536) return STRATUM_INVALID;
    listeners_.emplace(next_, Listener{owner, std::string(id), version, payload_size, callback, context});
    token = next_++;
    return STRATUM_OK;
}

StratumResult Events::unsubscribe(Owner owner, StratumToken token) {
    if (dispatching_) return STRATUM_WRONG_STATE;
    const auto it = listeners_.find(token);
    if (it == listeners_.end() || it->second.owner != owner) return STRATUM_NOT_FOUND;
    listeners_.erase(it);
    return STRATUM_OK;
}

StratumResult Events::publish(const StratumEvent& event) {
    if (dispatching_) return STRATUM_WRONG_STATE;
    if (event.size != sizeof(event) || !event.id || !valid_id(event.id) || !event.version ||
        event.payload_size > 65536 || (event.payload_size && !event.payload)) return STRATUM_INVALID;
    for (const auto& [token, listener] : listeners_) {
        if (listener.id == event.id && listener.version == event.version &&
            listener.payload_size != event.payload_size) return STRATUM_INVALID;
    }
    struct Dispatch {
        bool& active;
        ~Dispatch() { active = false; }
    } reset{dispatching_};
    dispatching_ = true;
    try {
        for (const auto& [token, listener] : listeners_) {
            if (listener.id == event.id && listener.version == event.version) {
                const auto result = listener.callback(listener.context, &event);
                if (result != STRATUM_OK) return result;
            }
        }
    } catch (...) { return STRATUM_FAILED; }
    return STRATUM_OK;
}

void Events::remove_owner(Owner owner) {
    if (dispatching_) throw std::logic_error("Owner cleanup during event dispatch");
    std::erase_if(listeners_, [&](const auto& pair) { return pair.second.owner == owner; });
}

Executor::Executor(uint32_t worker_count, size_t capacity, Logger& log)
    : log_(log), capacity_(capacity) {
    if (!worker_count || !capacity) throw std::invalid_argument("Executor needs workers and queue space");
    workers_.reserve(worker_count);
    try {
        for (uint32_t i = 0; i < worker_count; ++i) workers_.emplace_back([this] { work(); });
    } catch (...) {
        stop();
        throw;
    }
}

Executor::~Executor() { stop(); }

void Executor::add_owner(Owner owner) {
    std::lock_guard lock(mutex_);
    if (closing_ || !owners_.try_emplace(owner).second) throw std::logic_error("Invalid executor owner");
}

StratumResult Executor::submit(Owner owner, StratumTaskFn run, void* context) {
    if (!run) return STRATUM_INVALID;
    std::lock_guard lock(mutex_);
    const auto it = owners_.find(owner);
    if (closing_ || it == owners_.end() || it->second.cancelled.load()) return STRATUM_WRONG_STATE;
    if (queue_.size() >= capacity_) return STRATUM_BUSY;
    queue_.push_back({owner, run, context});
    ready_.notify_one();
    return STRATUM_OK;
}

void Executor::cancel_and_drain(Owner owner) {
    std::unique_lock lock(mutex_);
    const auto it = owners_.find(owner);
    if (it == owners_.end()) return;
    it->second.cancelled.store(true);
    std::erase_if(queue_, [&](const Job& job) { return job.owner == owner; });
    drained_.wait(lock, [&] { return it->second.running == 0; });
    owners_.erase(it);
}

size_t Executor::pending() {
    std::lock_guard lock(mutex_);
    size_t count = queue_.size();
    for (const auto& [owner, state] : owners_) count += state.running;
    return count;
}

void Executor::work() {
    for (;;) {
        std::unique_lock lock(mutex_);
        ready_.wait(lock, [&] { return closing_ || !queue_.empty(); });
        if (closing_) return;
        const auto job = queue_.front();
        queue_.pop_front();
        auto& owner = owners_.at(job.owner);
        ++owner.running;
        lock.unlock();

        StratumResult result = STRATUM_FAILED;
        try {
            result = job.run(job.context, [](const void* flag) -> uint32_t {
                return static_cast<const std::atomic_bool*>(flag)->load() ? 1u : 0u;
            }, &owner.cancelled);
        } catch (...) {
            // Last-resort containment. Modules are required to catch their own exceptions.
        }
        if (result != STRATUM_OK) {
            try {
                log_.write(Level::error, "tasks",
                           "Owner " + std::to_string(job.owner) + " returned " + std::to_string(result));
            } catch (...) {
                // A logging failure must never prevent draining a DLL callback.
            }
        }
        lock.lock();
        --owner.running;
        drained_.notify_all();
    }
}

void Executor::stop() {
    {
        std::lock_guard lock(mutex_);
        if (closing_) return;
        closing_ = true;
        queue_.clear();
        for (auto& [owner, state] : owners_) state.cancelled.store(true);
    }
    ready_.notify_all();
    for (auto& worker : workers_) if (worker.joinable()) worker.join();
    std::lock_guard lock(mutex_);
    owners_.clear();
}
}
