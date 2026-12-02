#pragma once

#include <stratum/math/scalar.hpp>

#include <bit>
#include <cstdint>
#include <limits>

namespace stratum::math {
class Random {
public:
    explicit constexpr Random(std::uint64_t seed, std::uint64_t stream) noexcept
        : increment_((stream << 1) | 1) {
        Step();
        state_ += seed;
        Step();
    }

    constexpr std::uint32_t NextU32() noexcept {
        const auto previous = state_;
        Step();
        const auto bits = static_cast<std::uint32_t>((previous ^ (previous >> 18)) >> 27);
        return std::rotr(bits, static_cast<int>(previous >> 59));
    }

    [[nodiscard]] constexpr std::optional<std::uint32_t> TryUniformU32(std::uint32_t lower,
                                                                       std::uint32_t upper) noexcept {
        if (upper < lower) return std::nullopt;
        const auto count = static_cast<std::uint64_t>(upper) - lower + 1;
        constexpr std::uint64_t domain = std::uint64_t{1} << 32;
        if (count == domain) return NextU32();
        const auto limit = static_cast<std::uint32_t>(domain % count);
        std::uint32_t value;
        do { value = NextU32(); } while (value < limit);
        return lower + static_cast<std::uint32_t>(value % count);
    }

    constexpr float NextFloat01() noexcept {
        return static_cast<float>(NextU32() >> 8) * 0x1.0p-24f;
    }

    [[nodiscard]] std::optional<float> TryUniformFloat(float lower, float upper) noexcept {
        if (!IsFinite(lower) || !IsFinite(upper) || !(lower < upper)) return std::nullopt;
        const auto sample = Lerp(static_cast<double>(lower), static_cast<double>(upper),
                                 static_cast<double>(NextFloat01()));
        const auto rounded = static_cast<float>(sample);
        return rounded < upper ? rounded : std::nextafter(upper, lower);
    }

private:
    constexpr void Step() noexcept { state_ = state_ * 6364136223846793005ULL + increment_; }
    std::uint64_t state_{};
    std::uint64_t increment_;
};
}
