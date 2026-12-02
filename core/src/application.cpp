#include <stratum/core/module_manager.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace stratum {
Application::Application(Settings settings) : settings_(std::move(settings)) {
    settings_.validate();
}

int Application::run(const AppHooks& hooks) {
    if (state_ != AppState::created) throw std::logic_error("Application can only run once");
    try {
        Logger log(settings_.log_dir, settings_.log_level);
        try {
            log.write(Level::info, "application", std::string(engine_version) + " " + std::string(build_config) +
                      " profile=" + std::string(name(settings_.profile)));
            SteadyClock clock;
            ModuleManager modules(log, settings_.workers, [this] { request_stop(); }, clock);
            AppAccess access{log, modules, [this] { request_stop(); }};
            uint64_t ticks{};
            bool opened{};

            try {
                modules.start(settings_.module_dir, settings_.profile);
                if (hooks.open) {
                    opened = true;
                    hooks.open(access);
                }
                state_ = AppState::running;
                const auto step_ns = Nanoseconds(std::chrono::seconds(1)) / settings_.tick_hz;
                FixedClock scheduler(clock, step_ns, std::chrono::milliseconds(settings_.max_frame_ms),
                                     settings_.max_catch_up);
                while (!stop_.load()) {
                    if (hooks.pump) hooks.pump(access);
                    const auto frame = scheduler.advance();
                    if (frame.clamped || frame.dropped) {
                        log.write(Level::warn, "clock", "frame_ns=" + std::to_string(frame.dt.count()) +
                                  " clamped=" + std::to_string(frame.clamped) +
                                  " dropped_steps=" + std::to_string(frame.dropped));
                    }
                    for (uint32_t i = 0; i < frame.steps && !stop_.load(); ++i) {
                        modules.tick(++ticks, static_cast<uint64_t>(step_ns.count()));
                        if (settings_.ticks && ticks >= *settings_.ticks) request_stop();
                    }
                    if (!stop_.load()) {
                        const auto wait = hooks.pump
                            ? std::min(scheduler.until_next(), Nanoseconds(std::chrono::milliseconds(8)))
                            : scheduler.until_next();
                        std::this_thread::sleep_for(wait);
                    }
                }
                state_ = AppState::stopping;
                if (opened && hooks.close) {
                    opened = false;
                    hooks.close(access);
                }
                modules.stop();
                log.write(Level::info, "application", "Stopped ticks=" + std::to_string(ticks));
                log.flush();
                state_ = AppState::stopped;
                return 0;
            } catch (...) {
                state_ = AppState::stopping;
                if (opened && hooks.close) {
                    try { hooks.close(access); }
                    catch (...) {}
                }
                modules.stop();
                throw;
            }
        } catch (const std::exception& error) {
            log.write(Level::error, "application", error.what());
            log.flush();
        }
    } catch (const std::exception& error) {
        std::cerr << "Stratum: " << error.what() << '\n';
    } catch (...) {
        std::cerr << "Stratum: unexpected application failure\n";
    }
    state_ = AppState::failed;
    return 1;
}

int run_host(int argc, wchar_t** argv, Profile fallback, std::string_view executable, const AppHooks& hooks) {
    try {
        const auto cli = parse_command(arguments(argc, argv));
        if (cli.help) {
            print_help(executable);
            return 0;
        }
        if (cli.version) {
            std::cout << executable << " " << engine_version << " (" << build_config << ")\n";
            return 0;
        }
        const auto settings = resolve_settings(fallback, cli, executable_directory(), user_directory());
        if (fallback != Profile::editor && settings.profile == Profile::editor) {
            throw std::runtime_error("RuntimeHost cannot load the editor profile");
        }
        Application app(settings);
        return settings.profile == Profile::editor ? app.run(hooks) : app.run();
    } catch (const std::exception& error) {
        std::cerr << executable << ": " << error.what() << '\n';
        return 2;
    }
}
}
