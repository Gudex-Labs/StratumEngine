#pragma once

#include <stratum/math/matrix.hpp>

namespace stratum::math {
struct Quaternion {
    float x{}, y{}, z{}, w{1};

    static constexpr Quaternion Identity() noexcept { return {}; }
    constexpr bool operator==(const Quaternion&) const = default;
};
static_assert(sizeof(Quaternion) == 16 && alignof(Quaternion) == alignof(float));
static_assert(std::is_standard_layout_v<Quaternion> && std::is_trivially_copyable_v<Quaternion>);

struct EulerAngles {
    float roll{}, pitch{}, yaw{};
};

constexpr Vec4 Components(Quaternion q) noexcept { return {q.x, q.y, q.z, q.w}; }
constexpr Quaternion Conjugate(Quaternion q) noexcept { return {-q.x, -q.y, -q.z, q.w}; }
constexpr Quaternion operator-(Quaternion q) noexcept { return {-q.x, -q.y, -q.z, -q.w}; }
constexpr float Dot(Quaternion a, Quaternion b) noexcept { return Dot(Components(a), Components(b)); }
constexpr float LengthSquared(Quaternion q) noexcept { return Dot(q, q); }
inline float Length(Quaternion q) noexcept { return Length(Components(q)); }
inline bool IsFinite(Quaternion q) noexcept { return IsFinite(Components(q)); }
constexpr Quaternion operator*(Quaternion a, Quaternion b) noexcept {
    const Vec3 av{a.x, a.y, a.z}, bv{b.x, b.y, b.z};
    const auto v = bv * a.w + av * b.w + Cross(av, bv);
    return {v.x, v.y, v.z, a.w * b.w - Dot(av, bv)};
}

// Hot path for a finite unit quaternion. TryRotate accepts any finite nonzero quaternion.
constexpr Vec3 RotateUnit(Quaternion unit, Vec3 v) noexcept {
    const Vec3 axis{unit.x, unit.y, unit.z};
    const Vec3 twiceCross = 2 * Cross(axis, v);
    return v + unit.w * twiceCross + Cross(axis, twiceCross);
}

[[nodiscard]] std::optional<Quaternion> TryNormalize(Quaternion q) noexcept;
[[nodiscard]] std::optional<Quaternion> TryInverse(Quaternion q) noexcept;
[[nodiscard]] std::optional<Vec3> TryRotate(Quaternion q, Vec3 v) noexcept;
[[nodiscard]] std::optional<Quaternion> TryAxisAngle(Vec3 axis, float radians) noexcept;
[[nodiscard]] std::optional<Mat3> TryToMatrix(Quaternion q) noexcept;
[[nodiscard]] std::optional<Quaternion> TryFromMatrix(const Mat3& matrix) noexcept;
[[nodiscard]] std::optional<Quaternion> TryNlerp(Quaternion from, Quaternion to, float t) noexcept;
[[nodiscard]] std::optional<Quaternion> TrySlerp(Quaternion from, Quaternion to, float t) noexcept;
[[nodiscard]] std::optional<Quaternion> TryFromEuler(EulerAngles euler) noexcept;
[[nodiscard]] std::optional<EulerAngles> TryToEuler(Quaternion q) noexcept;
[[nodiscard]] std::optional<Quaternion> TryLookRotation(Vec3 forward, Vec3 upHint) noexcept;
}
