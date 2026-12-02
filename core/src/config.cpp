#include "json.hpp"

#include <array>
#include <charconv>
#include <iostream>

namespace stratum {
namespace {
constexpr std::array profile_names{"editor", "runtime", "headless"};
constexpr std::array level_names{"trace", "debug", "info", "warn", "error", "fatal"};

template<class Enum, size_t Size>
Enum parse_enum(std::string_view text, const std::array<const char*, Size>& names, const char* field) {
    for (size_t i = 0; i < names.size(); ++i) {
        if (text == names[i]) return static_cast<Enum>(i);
    }
    throw std::invalid_argument(std::string("Invalid ") + field + ": " + std::string(text));
}

fs::path anchored(const fs::path& base, const fs::path& value) {
    if (value.empty() || (!value.is_absolute() && value.has_root_path())) {
        throw std::runtime_error("Expected an absolute or unqualified relative path");
    }
    return fs::absolute(base / value).lexically_normal();
}

void apply_config(Settings& result, const fs::path& path) {
    using namespace detail;
    try {
        const auto value = read_json(path);
        keys(value, {"schema", "profile", "module_dir", "log_dir", "log_level", "ticks", "tick_hz",
                     "max_catch_up", "max_frame_ms", "workers"});
        natural(value.at("schema"), "schema", 1, 1);
        if (value.contains("profile")) result.profile = parse_profile(string(value["profile"], "profile"));
        if (value.contains("module_dir"))
            result.module_dir = anchored(path.parent_path(), from_utf8(string(value["module_dir"], "module_dir")));
        if (value.contains("log_dir"))
            result.log_dir = anchored(path.parent_path(), from_utf8(string(value["log_dir"], "log_dir")));
        if (value.contains("log_level")) result.log_level = parse_level(string(value["log_level"], "log_level"));
        if (value.contains("ticks")) {
            if (value["ticks"].is_null()) result.ticks.reset();
            else result.ticks = natural(value["ticks"], "ticks", 1, 1000000000);
        }
        const auto number = [&](const char* key, uint32_t& target, uint32_t maximum) {
            if (value.contains(key)) target = static_cast<uint32_t>(natural(value[key], key, 1, maximum));
        };
        number("tick_hz", result.tick_hz, 1000);
        number("max_catch_up", result.max_catch_up, 64);
        number("max_frame_ms", result.max_frame_ms, 10000);
        number("workers", result.workers, 16);
        result.validate();
    } catch (const std::exception& error) {
        throw std::runtime_error("Config " + utf8(path) + ": " + error.what());
    }
}
}

void Settings::validate() const {
    name(profile);
    name(log_level);
    if (!module_dir.is_absolute() || !log_dir.is_absolute() ||
        tick_hz < 1 || tick_hz > 1000 ||
        max_catch_up < 1 || max_catch_up > 64 ||
        max_frame_ms < 1 || max_frame_ms > 10000 ||
        workers < 1 || workers > 16 ||
        max_frame_ms * tick_hz < 1000 ||
        (ticks && (*ticks < 1 || *ticks > 1000000000))) {
        throw std::runtime_error("Invalid Foundation settings (check paths, ticks and scheduler limits)");
    }
}

std::string_view name(Profile value) { return profile_names.at(static_cast<size_t>(value)); }
std::string_view name(Level value) { return level_names.at(static_cast<size_t>(value)); }
Profile parse_profile(std::string_view text) { return parse_enum<Profile>(text, profile_names, "profile"); }
Level parse_level(std::string_view text) { return parse_enum<Level>(text, level_names, "log level"); }

Command parse_command(std::span<const std::string> args) {
    Command cli;
    std::set<std::string> seen;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto& flag = args[i];
        if (!seen.insert(flag).second) throw std::invalid_argument("Duplicate argument " + flag);
        const auto next = [&]() -> std::string_view {
            if (++i == args.size() || args[i].empty() || args[i].starts_with("--")) {
                throw std::invalid_argument("Missing value for " + flag);
            }
            return args[i];
        };
        if (flag == "--help") cli.help = true;
        else if (flag == "--version") cli.version = true;
        else if (flag == "--headless") cli.headless = true;
        else if (flag == "--config") cli.config = from_utf8(next());
        else if (flag == "--module-dir") cli.module_dir = from_utf8(next());
        else if (flag == "--log-level") cli.log_level = parse_level(next());
        else if (flag == "--ticks") {
            const auto text = next();
            uint64_t count{};
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
            if (error != std::errc{} || end != text.data() + text.size() ||
                count < 1 || count > 1000000000) {
                throw std::invalid_argument("--ticks expects an integer from 1 to 1000000000");
            }
            cli.ticks = count;
        } else throw std::invalid_argument("Unknown argument " + flag);
    }
    return cli;
}

Settings resolve_settings(Profile fallback, const Command& cli, const fs::path& app_dir,
                          const fs::path& data_dir) {
    Settings result;
    result.profile = fallback;
    result.module_dir = fs::absolute(app_dir / "modules");
    result.log_dir = fs::absolute(data_dir / "logs");
    const auto default_config = fs::absolute(data_dir / (std::string(name(fallback)) + ".json"));
    if (cli.config) apply_config(result, anchored(fs::current_path(), *cli.config));
    else if (fs::exists(default_config)) apply_config(result, default_config);

    if (cli.headless) result.profile = Profile::headless;
    if (cli.ticks) result.ticks = cli.ticks;
    if (cli.module_dir) result.module_dir = anchored(fs::current_path(), *cli.module_dir);
    if (cli.log_level) result.log_level = *cli.log_level;
    result.validate();
    return result;
}

void save_settings(const fs::path& path, const Settings& settings) {
    settings.validate();
    if (fs::exists(path)) {
        Settings previous = settings;
        apply_config(previous, path);
    }
    using detail::Json;
    const Json data = {
        {"schema", 1}, {"profile", name(settings.profile)}, {"module_dir", utf8(settings.module_dir)},
        {"log_dir", utf8(settings.log_dir)}, {"log_level", name(settings.log_level)},
        {"ticks", settings.ticks ? Json(*settings.ticks) : Json(nullptr)}, {"tick_hz", settings.tick_hz},
        {"max_catch_up", settings.max_catch_up}, {"max_frame_ms", settings.max_frame_ms},
        {"workers", settings.workers}
    };
    replace_text(path, data.dump(2) + "\n");
}

void print_help(std::string_view executable, bool inspector) {
    if (inspector) {
        std::cout << executable
                  << " [--help] [--version] [--profile editor|runtime|headless] [--module-dir PATH]\n";
    } else {
        std::cout << executable << " [--help] [--version] [--headless] [--ticks N]\n"
                  << "  [--module-dir PATH] [--log-level trace|debug|info|warn|error|fatal] [--config PATH]\n";
    }
}
}
