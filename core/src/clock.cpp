#include <stratum/core/foundation.hpp>

#include <algorithm>
#include <stdexcept>

namespace stratum {
Nanoseconds SteadyClock::now() const {
    return std::chrono::duration_cast<Nanoseconds>(std::chrono::steady_clock::now().time_since_epoch());
}

FixedClock::FixedClock(const Clock& clock, Nanoseconds step, Nanoseconds max_frame, uint32_t max_catch_up)
    : clock_(clock), step_(step), max_frame_(max_frame), max_catch_up_(max_catch_up),
      previous_(clock.now()) {
    if (step.count() <= 0 || max_frame < step || max_catch_up == 0 ||
        max_frame > Nanoseconds::max() - step) throw std::invalid_argument("Invalid fixed clock limits");
}

Frame FixedClock::advance() {
    const auto now = std::max(clock_.now(), previous_);
    const auto elapsed = now - previous_;
    previous_ = now;
    const auto dt = std::min(elapsed, max_frame_);
    accumulated_ += dt;
    const auto due = static_cast<uint64_t>(accumulated_ / step_);
    const auto steps = static_cast<uint32_t>(std::min<uint64_t>(due, max_catch_up_));
    accumulated_ %= step_;
    return {dt, steps, elapsed > max_frame_, due - steps};
}
}
