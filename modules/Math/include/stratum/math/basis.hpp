#pragma once

#include <stratum/math/geometry.hpp>
#include <stratum/math/quaternion.hpp>

namespace stratum::math {
template <std::floating_point T> constexpr T CmToMeters(T cm) noexcept { return cm * T(0.01); }
template <std::floating_point T> constexpr T MetersToCm(T meters) noexcept { return meters * T(100); }

inline constexpr Mat3 YUpBasis({0, 0, -1, -1, 0, 0, 0, 1, 0});

template <std::floating_point T>
constexpr Vector<T, 3> ToYUpDirection(Vector<T, 3> v) noexcept { return {-v.y, v.z, -v.x}; }
template <std::floating_point T>
constexpr Vector<T, 3> FromYUpDirection(Vector<T, 3> v) noexcept { return {-v.z, -v.x, v.y}; }
template <std::floating_point T>
constexpr Vector<T, 3> ToYUpMeters(Vector<T, 3> cm) noexcept { return ToYUpDirection(cm) * T(0.01); }
template <std::floating_point T>
constexpr Vector<T, 3> FromYUpMeters(Vector<T, 3> meters) noexcept {
    return FromYUpDirection(meters) * T(100);
}
template <std::floating_point T>
constexpr Vector<T, 3> ToYUpMetersPerSecond(Vector<T, 3> cmPerSecond) noexcept {
    return ToYUpMeters(cmPerSecond);
}
template <std::floating_point T>
constexpr Vector<T, 3> FromYUpMetersPerSecond(Vector<T, 3> metersPerSecond) noexcept {
    return FromYUpMeters(metersPerSecond);
}
template <std::floating_point T>
constexpr Vector<T, 3> ToYUpMetersPerSecondSquared(Vector<T, 3> cmPerSecondSquared) noexcept {
    return ToYUpMeters(cmPerSecondSquared);
}
template <std::floating_point T>
constexpr Vector<T, 3> FromYUpMetersPerSecondSquared(Vector<T, 3> metersPerSecondSquared) noexcept {
    return FromYUpMeters(metersPerSecondSquared);
}
[[nodiscard]] inline std::optional<Quaternion> TryToYUpRotation(Quaternion stratumRotation) noexcept {
    const auto r = TryToMatrix(stratumRotation);
    return r ? TryFromMatrix(YUpBasis * *r * Transpose(YUpBasis)) : std::nullopt;
}
[[nodiscard]] inline std::optional<Quaternion> TryFromYUpRotation(Quaternion yUpRotation) noexcept {
    const auto r = TryToMatrix(yUpRotation);
    return r ? TryFromMatrix(Transpose(YUpBasis) * *r * YUpBasis) : std::nullopt;
}
[[nodiscard]] inline std::optional<Aabb> TryToYUpMeters(const Aabb& boundsInCm) noexcept {
    return TryTransformBounds(FromLinear(YUpBasis * 0.01f), boundsInCm);
}
[[nodiscard]] inline std::optional<Aabb> TryFromYUpMeters(const Aabb& boundsInMeters) noexcept {
    return TryTransformBounds(FromLinear(Transpose(YUpBasis) * 100), boundsInMeters);
}
}
