#pragma once

#include <stratum/core/foundation.hpp>

#include <condition_variable>
#include <deque>
#include <map>
#include <thread>

namespace stratum::detail {
using Owner = uint64_t;
using Ownership = std::function<bool(Owner)>;

class Registry {
public:
    StratumResult add(Owner owner, std::string_view id, const StratumService& service, StratumToken& token);
    StratumResult remove(Owner owner, StratumToken token);
    bool contains(Owner owner, const ServiceDeclaration& declaration) const;
    void activate(Owner owner);
    void remove_owner(Owner owner);
    StratumResult query(std::string_view id, uint32_t version, StratumService& out,
                        const Ownership& allowed) const;
    size_t size() const { return records_.size(); }

private:
    struct Record {
        Owner owner;
        StratumToken token;
        StratumService service;
        bool active{};
    };
    using Key = std::pair<std::string, uint32_t>;
    std::map<Key, Record> records_;
    StratumToken next_{1};
};

class Events {
public:
    StratumResult subscribe(Owner owner, std::string_view id, uint32_t version, uint32_t payload_size,
                            StratumEventFn callback, void* context, StratumToken& token);
    StratumResult unsubscribe(Owner owner, StratumToken token);
    StratumResult publish(const StratumEvent& event);
    void remove_owner(Owner owner);
    size_t size() const { return listeners_.size(); }

private:
    struct Listener {
        Owner owner;
        std::string id;
        uint32_t version;
        uint32_t payload_size;
        StratumEventFn callback;
        void* context;
    };
    // Token order also defines delivery order.
    std::map<StratumToken, Listener> listeners_;
    StratumToken next_{1};
    bool dispatching_{};
};

class Executor {
public:
    Executor(uint32_t worker_count, size_t capacity, Logger& log);
    ~Executor();
    void add_owner(Owner owner);
    StratumResult submit(Owner owner, StratumTaskFn run, void* context);
    void cancel_and_drain(Owner owner);
    void stop();
    size_t pending();

private:
    struct OwnerState {
        std::atomic_bool cancelled{false};
        size_t running{};
    };
    struct Job {
        Owner owner;
        StratumTaskFn run;
        void* context;
    };

    void work();

    Logger& log_;
    const size_t capacity_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::condition_variable drained_;
    std::map<Owner, OwnerState> owners_;
    std::deque<Job> queue_;
    std::vector<std::thread> workers_;
    bool closing_{};
};
}
