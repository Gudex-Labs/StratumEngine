#include <stratum/ui/foundation.hpp>
#include <stratum/core/module_manager.hpp>
#include <stratum/window.h>

#include <stdexcept>

namespace stratum::ui {
namespace {
constexpr char title[] = "Stratum Engine | Foundation 0.1.0";

const StratumWindowFunctions& window_api(AppAccess& access, StratumService& service) {
    service.size = sizeof(service);
    if (access.modules.query(STRATUM_WINDOW_ID, STRATUM_WINDOW_VERSION, service) != STRATUM_OK ||
        service.functions_size != sizeof(StratumWindowFunctions)) {
        throw std::runtime_error("EditorHost requires the Platform Window v1 service");
    }
    return *static_cast<const StratumWindowFunctions*>(service.functions);
}

void log_window(Logger& log, std::string_view action, const StratumWindowEvent& event) {
    log.write(Level::info, "foundation.window",
              std::string(action) + " logical=" + std::to_string(event.width) + "x" +
              std::to_string(event.height) + " pixels=" + std::to_string(event.pixel_width) + "x" +
              std::to_string(event.pixel_height) + " scale=" + std::to_string(event.scale));
}
}

StratumResult FoundationWindow::event(void* context, const StratumEvent* message) noexcept {
    if (!context || !message || !message->payload || message->payload_size != sizeof(StratumWindowEvent)) {
        return STRATUM_INVALID;
    }
    auto& access = *static_cast<AppAccess*>(context);
    const auto& event = *static_cast<const StratumWindowEvent*>(message->payload);
    try {
        switch (event.kind) {
        case STRATUM_WINDOW_RESIZED: log_window(access.log, "Resized", event); break;
        case STRATUM_WINDOW_DPI_CHANGED: log_window(access.log, "DPI changed", event); break;
        case STRATUM_WINDOW_MINIMIZED: log_window(access.log, "Minimized", event); break;
        case STRATUM_WINDOW_RESTORED: log_window(access.log, "Restored", event); break;
        case STRATUM_WINDOW_CLOSE:
            access.request_stop();
            log_window(access.log, "Close requested", event);
            break;
        default: return STRATUM_INVALID;
        }
    } catch (...) { return STRATUM_FAILED; }
    return STRATUM_OK;
}

AppHooks FoundationWindow::hooks() {
    return {
        [this](AppAccess& access) {
            StratumService service{};
            const auto& api = window_api(access, service);
            const StratumWindowOptions options{sizeof(options), title, 1280, 720, 480, 320};
            StratumWindowEvent metrics{};
            if (api.create_window(service.context, &options, &metrics) != STRATUM_OK) {
                throw std::runtime_error("Cannot create Foundation window");
            }
            subscription_ = access.modules.subscribe(STRATUM_WINDOW_EVENT_ID, STRATUM_WINDOW_VERSION,
                                                       sizeof(StratumWindowEvent), event, &access);
            log_window(access.log, "Opened", metrics);
            access.log.flush();
        },
        [](AppAccess& access) {
            StratumService service{};
            const auto& api = window_api(access, service);
            if (api.pump(service.context) != STRATUM_OK) throw std::runtime_error("Window event pump failed");
        },
        [this](AppAccess& access) {
            if (subscription_) access.modules.unsubscribe(subscription_);
            subscription_ = 0;
            // PlatformSDL closes its window during Stop even if open only partially completed.
        }
    };
}
}
