#pragma once

#include <stratum/core/abi.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace stratum {
namespace fs = std::filesystem;
inline constexpr std::string_view engine_version = "0.1.0-foundation.1";
inline constexpr std::string_view build_config = STRATUM_BUILD_CONFIG;
using Nanoseconds = std::chrono::nanoseconds;

std::string utf8(const fs::path& path);
fs::path from_utf8(std::string_view text);
fs::path executable_directory();
fs::path user_directory();
std::string read_text(const fs::path& path);
void replace_text(const fs::path& path, std::string_view text);
bool valid_id(std::string_view id);
bool valid_version(std::string_view version);

enum class Profile { editor, runtime, headless };
enum class Level : uint32_t { trace, debug, info, warn, error, fatal };

std::string_view name(Profile profile);
Profile parse_profile(std::string_view text);
std::string_view name(Level level);
Level parse_level(std::string_view text);

struct Settings {
    Profile profile{Profile::headless};
    fs::path module_dir;
    fs::path log_dir;
    Level log_level{Level::info};
    std::optional<uint64_t> ticks;
    uint32_t tick_hz{60};
    uint32_t max_catch_up{4};
    uint32_t max_frame_ms{250};
    uint32_t workers{2};

    void validate() const;
};

struct Command {
    bool help{};
    bool version{};
    bool headless{};
    std::optional<uint64_t> ticks;
    std::optional<fs::path> module_dir;
    std::optional<Level> log_level;
    std::optional<fs::path> config;
};

std::vector<std::string> arguments(int argc, wchar_t** argv);
Command parse_command(std::span<const std::string> args);
Settings resolve_settings(Profile fallback, const Command& cli, const fs::path& app_dir,
                          const fs::path& data_dir);
void save_settings(const fs::path& path, const Settings& settings);
void print_help(std::string_view executable, bool inspector = false);

class Logger {
public:
    Logger(const fs::path& directory, Level minimum);
    ~Logger();
    void write(Level level, std::string_view category, std::string_view message);
    void flush();
    const fs::path& path() const { return path_; }

private:
    Level minimum_;
    fs::path path_;
    std::ofstream file_;
    std::mutex mutex_;
};

struct Dependency {
    std::string id;
    std::string version;
    bool required;
};

struct ServiceDeclaration {
    std::string id;
    uint32_t version;
    bool operator==(const ServiceDeclaration&) const = default;
};

struct Manifest {
    std::string id;
    std::string version;
    uint32_t abi;
    fs::path library;
    std::vector<Profile> profiles;
    std::vector<Dependency> dependencies;
    std::vector<ServiceDeclaration> provides;
};

std::vector<Manifest> load_plan(const fs::path& directory, Profile profile);

class Clock {
public:
    virtual ~Clock() = default;
    virtual Nanoseconds now() const = 0;
};

class SteadyClock final : public Clock {
public:
    Nanoseconds now() const override;
};

struct Frame {
    Nanoseconds dt;
    uint32_t steps;
    bool clamped;
    uint64_t dropped;
};

class FixedClock {
public:
    FixedClock(const Clock& clock, Nanoseconds step, Nanoseconds max_frame, uint32_t max_catch_up);
    Frame advance();
    Nanoseconds until_next() const { return step_ - accumulated_; }

private:
    const Clock& clock_;
    Nanoseconds step_;
    Nanoseconds max_frame_;
    uint32_t max_catch_up_;
    Nanoseconds previous_;
    Nanoseconds accumulated_{};
};

class ModuleManager;
enum class AppState { created, running, stopping, stopped, failed };

struct AppAccess {
    Logger& log;
    ModuleManager& modules;
    std::function<void()> request_stop;
};

struct AppHooks {
    std::function<void(AppAccess&)> open;
    std::function<void(AppAccess&)> pump;
    std::function<void(AppAccess&)> close;
};

class Application {
public:
    explicit Application(Settings settings);
    int run(const AppHooks& hooks = {});
    AppState state() const { return state_; }
    void request_stop() { stop_.store(true); }

private:
    Settings settings_;
    AppState state_{AppState::created};
    std::atomic_bool stop_{false};
};

int run_host(int argc, wchar_t** argv, Profile fallback, std::string_view executable,
             const AppHooks& editor_hooks = {});
}

