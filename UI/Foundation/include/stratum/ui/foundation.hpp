#pragma once

#include <stratum/core/foundation.hpp>

namespace stratum::ui {
class FoundationWindow {
public:
    AppHooks hooks();

private:
    static StratumResult event(void* context, const StratumEvent* message) noexcept;
    StratumToken subscription_{};
};
}
