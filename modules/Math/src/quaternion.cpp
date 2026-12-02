#include <stratum/math/quaternion.hpp>

#include "internal.hpp"

namespace stratum::math {
namespace {
using detail::Wide4;

constexpr Wide4 Wide(Quaternion q) noexcept { return {q.x, q.y, q.z, q.w}; }

std::optional<Quaternion> Store(Wide4 v) noexcept {
    if (!IsFinite(v) || detail::MaxAbs(v) > std::numeric_limits<float>::max()) return std::nullopt;
    return Quaternion{static_cast<float>(v.x), static_cast<float>(v.y),
                      static_cast<float>(v.z), static_cast<float>(v.w)};
}

std::optional<Mat3> RotationMatrix(Wide4 q) noexcept {
    const auto [x, y, z, w] = q;
    return Mat3({
        static_cast<float>(1 - 2 * (y*y + z*z)),
        static_cast<float>(2 * (x*y + z*w)),
        static_cast<float>(2 * (x*z - y*w)),
        static_cast<float>(2 * (x*y - z*w)),
        static_cast<float>(1 - 2 * (x*x + z*z)),
        static_cast<float>(2 * (y*z + x*w)),
        static_cast<float>(2 * (x*z + y*w)),
        static_cast<float>(2 * (y*z - x*w)),
        static_cast<float>(1 - 2 * (x*x + y*y))
    });
}

std::optional<Quaternion> Interpolate(Quaternion from, Quaternion to, float t, bool spherical) noexcept {
    if (!(t >= 0 && t <= 1)) return std::nullopt;
    const auto a = TryNormalize(Wide(from));
    auto b = TryNormalize(Wide(to));
    if (!a || !b) return std::nullopt;
    double cosine = Dot(*a, *b);
    if (cosine < 0) {
        *b = -*b;
        cosine = -cosine;
    }
    if (spherical && cosine < 0.9995) {
        const double angle = std::acos(Clamp(cosine, 0.0, 1.0));
        const double denominator = std::sin(angle);
        const auto result = (*a * std::sin((1.0 - t) * angle) + *b * std::sin(t * angle)) / denominator;
        const auto unit = TryNormalize(result);
        return unit ? Store(*unit) : std::nullopt;
    }
    const auto unit = TryNormalize(Lerp(*a, *b, t));
    return unit ? Store(*unit) : std::nullopt;
}
}

std::optional<Quaternion> TryNormalize(Quaternion q) noexcept {
    const auto unit = TryNormalize(Wide(q));
    return unit ? Store(*unit) : std::nullopt;
}
std::optional<Quaternion> TryInverse(Quaternion q) noexcept {
    if (!IsFinite(q)) return std::nullopt;
    const auto v = Wide(Conjugate(q));
    const double scale = detail::MaxAbs(v);
    if (scale == 0) return std::nullopt;
    const auto scaled = v / scale;
    return Store(scaled / (scale * LengthSquared(scaled)));
}
std::optional<Vec3> TryRotate(Quaternion q, Vec3 value) noexcept {
    const auto unit = TryNormalize(Wide(q));
    if (!unit || !IsFinite(value)) return std::nullopt;
    const DVec3 v = ToDouble(value), axis{unit->x, unit->y, unit->z};
    const auto twiceCross = 2 * Cross(axis, v);
    return TryToFloat(v + unit->w * twiceCross + Cross(axis, twiceCross));
}
std::optional<Quaternion> TryAxisAngle(Vec3 axis, float radians) noexcept {
    const auto direction = TryNormalize(ToDouble(axis));
    if (!direction || !IsFinite(radians)) return std::nullopt;
    const double half = static_cast<double>(radians) / 2;
    const auto v = *direction * std::sin(half);
    return Store({v.x, v.y, v.z, std::cos(half)});
}
std::optional<Mat3> TryToMatrix(Quaternion q) noexcept {
    const auto unit = TryNormalize(Wide(q));
    return unit ? RotationMatrix(*unit) : std::nullopt;
}

std::optional<Quaternion> TryFromMatrix(const Mat3& m) noexcept {
    constexpr double tolerance = 2e-5;
    if (!IsFinite(m)) return std::nullopt;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto axis = ToDouble(m.Column(i));
        if (Abs(Dot(axis, axis) - 1) > tolerance) return std::nullopt;
        for (std::size_t j = 0; j < i; ++j)
            if (Abs(Dot(axis, ToDouble(m.Column(j)))) > tolerance) return std::nullopt;
    }
    if (Abs(Determinant(m) - 1) > tolerance) return std::nullopt;

    const double trace = static_cast<double>(m(0, 0)) + m(1, 1) + m(2, 2);
    Wide4 q{};
    if (trace > 0) {
        const double scale = 2 * std::sqrt(1 + trace);
        q = {(m(2, 1) - m(1, 2)) / scale, (m(0, 2) - m(2, 0)) / scale,
             (m(1, 0) - m(0, 1)) / scale, scale / 4};
    } else {
        std::size_t i = 0;
        if (m(1, 1) > m(i, i)) i = 1;
        if (m(2, 2) > m(i, i)) i = 2;
        const auto j = (i + 1) % 3, k = (i + 2) % 3;
        const double scale = 2 * std::sqrt(1.0 + m(i, i) - m(j, j) - m(k, k));
        q[i] = scale / 4;
        q[j] = (m(j, i) + m(i, j)) / scale;
        q[k] = (m(k, i) + m(i, k)) / scale;
        q.w = (m(k, j) - m(j, k)) / scale;
    }
    const auto unit = TryNormalize(q);
    return unit ? Store(*unit) : std::nullopt;
}
std::optional<Quaternion> TryNlerp(Quaternion a, Quaternion b, float t) noexcept {
    return Interpolate(a, b, t, false);
}
std::optional<Quaternion> TrySlerp(Quaternion a, Quaternion b, float t) noexcept {
    return Interpolate(a, b, t, true);
}

std::optional<Quaternion> TryFromEuler(EulerAngles euler) noexcept {
    if (!IsFinite(euler.roll) || !IsFinite(euler.pitch) || !IsFinite(euler.yaw)) return std::nullopt;
    const double roll = 0.5 * euler.roll, pitch = 0.5 * euler.pitch, yaw = 0.5 * euler.yaw;
    const double sr = std::sin(roll), cr = std::cos(roll);
    const double sp = std::sin(pitch), cp = std::cos(pitch);
    const double sy = std::sin(yaw), cy = std::cos(yaw);
    return Store({cy*cp*sr - sy*sp*cr, cy*sp*cr + sy*cp*sr,
                  sy*cp*cr - cy*sp*sr, cy*cp*cr + sy*sp*sr});
}

std::optional<EulerAngles> TryToEuler(Quaternion q) noexcept {
    const auto m = TryToMatrix(q);
    if (!m) return std::nullopt;
    const double cosine = std::hypot(static_cast<double>((*m)(0, 0)), (*m)(1, 0));
    const double pitch = std::atan2(-static_cast<double>((*m)(2, 0)), cosine);
    if (cosine <= 2e-6) {
        return EulerAngles{0, static_cast<float>(std::copysign(HalfPi<double>, pitch)),
                          std::atan2(-(*m)(0, 1), (*m)(1, 1))};
    }
    return EulerAngles{std::atan2((*m)(2, 1), (*m)(2, 2)), static_cast<float>(pitch),
                       std::atan2((*m)(1, 0), (*m)(0, 0))};
}
std::optional<Quaternion> TryLookRotation(Vec3 forward, Vec3 upHint) noexcept {
    const auto basis = TryOrthonormalBasis(forward, upHint);
    if (!basis) return std::nullopt;
    const auto [f, l, u] = *basis;
    return TryFromMatrix(Mat3({f.x, f.y, f.z, l.x, l.y, l.z, u.x, u.y, u.z}));
}
}
