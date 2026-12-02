#pragma once

#include <cmath>
#include <concepts>
#include <numbers>
#include <optional>

namespace stratum::math {
template <std::floating_point T> inline constexpr T Pi = std::numbers::pi_v<T>;
template <std::floating_point T> inline constexpr T Tau = T(2) * Pi<T>;
template <std::floating_point T> inline constexpr T HalfPi = Pi<T> / T(2);

template <std::floating_point T> constexpr T DegreesToRadians(T value) noexcept {
    return value * (Pi<T> / T(180));
}
template <std::floating_point T> constexpr T RadiansToDegrees(T value) noexcept {
    return value * (T(180) / Pi<T>);
}
template <std::floating_point T> constexpr T Abs(T value) noexcept { return value == T(0) ? T(0) : value < T(0) ? -value : value; }
template <std::floating_point T> constexpr T Min(T a, T b) noexcept { return b < a ? b : a; }
template <std::floating_point T> constexpr T Max(T a, T b) noexcept { return a < b ? b : a; }
template <std::floating_point T> constexpr int Sign(T value) noexcept { return (T(0) < value) - (value < T(0)); }
template <std::floating_point T> constexpr T Square(T value) noexcept { return value * value; }
template <std::floating_point T> bool IsFinite(T value) noexcept { return std::isfinite(value); }

template <std::floating_point T> constexpr T Clamp(T value, T lower, T upper) noexcept {
    if (!(lower <= upper)) return value;
    return value < lower ? lower : upper < value ? upper : value;
}
template <std::floating_point T> constexpr T Saturate(T value) noexcept { return Clamp(value, T(0), T(1)); }
template <std::floating_point T> constexpr T Lerp(T a, T b, T t) noexcept { return std::lerp(a, b, t); }

template <std::floating_point T>
[[nodiscard]] std::optional<T> InverseLerp(T a, T b, T value) noexcept {
    if (!IsFinite(a) || !IsFinite(b) || !IsFinite(value) || a == b) return std::nullopt;
    const T width = b - a;
    const T offset = value - a;
    const T scale = Max(Max(Abs(a), Abs(b)), Abs(value));
    const T ratio = IsFinite(width) && IsFinite(offset) ? offset / width
        : (value / scale - a / scale) / (b / scale - a / scale);
    if (!IsFinite(ratio)) return std::nullopt;
    return ratio;
}

template <std::floating_point T>
[[nodiscard]] std::optional<T> Remap(T value, T source0, T source1, T target0, T target1) noexcept {
    const auto t = InverseLerp(source0, source1, value);
    if (!t || !IsFinite(target0) || !IsFinite(target1)) return std::nullopt;
    const T result = Lerp(target0, target1, *t);
    if (!IsFinite(result)) return std::nullopt;
    return result;
}

template <std::floating_point T> constexpr T SmoothStep(T fraction) noexcept {
    const T t = Saturate(fraction);
    return t * t * (T(3) - T(2) * t);
}
template <std::floating_point T> constexpr T SmootherStep(T fraction) noexcept {
    const T t = Saturate(fraction);
    return t * t * t * (t * (t * T(6) - T(15)) + T(10));
}

template <std::floating_point T>
bool NearlyEqual(T a, T b, T absTol = T(1e-5), T relTol = T(1e-5)) noexcept {
    if (!IsFinite(a) || !IsFinite(b) || !IsFinite(absTol) || !IsFinite(relTol) ||
        absTol < T(0) || relTol < T(0)) return false;
    if (a == b) return true;
    const T scale = Max(Abs(a), Abs(b));
    const T difference = Abs(a - b);
    if (difference <= absTol) return true;
    return (IsFinite(difference) ? difference / scale : Abs(a / scale - b / scale)) <= relTol;
}

template <std::floating_point T> T WrapRadians(T radians) noexcept {
    T result = std::remainder(radians, Tau<T>);
    if (result >= Pi<T>) result -= Tau<T>;
    return result;
}

template <std::floating_point T>
[[nodiscard]] std::optional<T> MoveTowards(T value, T target, T maxDelta) noexcept {
    if (!IsFinite(value) || !IsFinite(target) || !IsFinite(maxDelta) || maxDelta < T(0))
        return std::nullopt;
    if (Abs(target - value) <= maxDelta) return target;
    // The step is directed toward a finite endpoint and does not pass it.
    return value < target ? value + maxDelta : value - maxDelta;
}
}
