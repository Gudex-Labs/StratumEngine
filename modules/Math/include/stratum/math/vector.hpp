#pragma once

#include <stratum/math/scalar.hpp>

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace stratum::math {
template <std::floating_point T, std::size_t N> struct Vector;

template <std::floating_point T> struct Vector<T, 2> {
    T x{}, y{};
    static constexpr std::size_t Size = 2;
    constexpr T& operator[](std::size_t i) {
        switch (i) {
        case 0: return x;
        case 1: return y;
        default: throw std::out_of_range("Vec2 index");
        }
    }
    constexpr const T& operator[](std::size_t i) const {
        return const_cast<Vector&>(*this)[i];
    }
    constexpr bool operator==(const Vector&) const = default;
};

template <std::floating_point T> struct Vector<T, 3> {
    T x{}, y{}, z{};
    static constexpr std::size_t Size = 3;
    constexpr T& operator[](std::size_t i) {
        switch (i) {
        case 0: return x;
        case 1: return y;
        case 2: return z;
        default: throw std::out_of_range("Vec3 index");
        }
    }
    constexpr const T& operator[](std::size_t i) const {
        return const_cast<Vector&>(*this)[i];
    }
    constexpr bool operator==(const Vector&) const = default;
};

template <std::floating_point T> struct Vector<T, 4> {
    T x{}, y{}, z{}, w{};
    static constexpr std::size_t Size = 4;
    constexpr T& operator[](std::size_t i) {
        switch (i) {
        case 0: return x;
        case 1: return y;
        case 2: return z;
        case 3: return w;
        default: throw std::out_of_range("Vec4 index");
        }
    }
    constexpr const T& operator[](std::size_t i) const {
        return const_cast<Vector&>(*this)[i];
    }
    constexpr bool operator==(const Vector&) const = default;
};

using Vec2 = Vector<float, 2>;
using Vec3 = Vector<float, 3>;
using Vec4 = Vector<float, 4>;
using DVec3 = Vector<double, 3>;

inline constexpr Vec3 Forward{1, 0, 0};
inline constexpr Vec3 Left{0, 1, 0};
inline constexpr Vec3 Right{0, -1, 0};
inline constexpr Vec3 Up{0, 0, 1};

static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
static_assert(sizeof(Vec2) == 8 && alignof(Vec2) == alignof(float));
static_assert(sizeof(Vec3) == 12 && alignof(Vec3) == alignof(float));
static_assert(sizeof(Vec4) == 16 && alignof(Vec4) == alignof(float));
static_assert(sizeof(DVec3) == 24 && alignof(DVec3) == alignof(double));
static_assert(std::is_trivially_copyable_v<Vec2> && std::is_standard_layout_v<Vec2>);
static_assert(std::is_trivially_copyable_v<Vec3> && std::is_standard_layout_v<Vec3>);
static_assert(std::is_trivially_copyable_v<Vec4> && std::is_standard_layout_v<Vec4>);
static_assert(std::is_trivially_copyable_v<DVec3> && std::is_standard_layout_v<DVec3>);

template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> operator+(Vector<T, N> a, Vector<T, N> b) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] += b[i];
    return a;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> operator-(Vector<T, N> a, Vector<T, N> b) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] -= b[i];
    return a;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> operator-(Vector<T, N> value) noexcept {
    for (std::size_t i = 0; i < N; ++i) value[i] = -value[i];
    return value;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> operator*(Vector<T, N> value, std::type_identity_t<T> factor) noexcept {
    for (std::size_t i = 0; i < N; ++i) value[i] *= factor;
    return value;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> operator*(std::type_identity_t<T> factor, Vector<T, N> value) noexcept {
    return value * factor;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> operator/(Vector<T, N> value, std::type_identity_t<T> divisor) noexcept {
    for (std::size_t i = 0; i < N; ++i) value[i] /= divisor;
    return value;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> ComponentMultiply(Vector<T, N> a, Vector<T, N> b) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] *= b[i];
    return a;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> ComponentDivide(Vector<T, N> a, Vector<T, N> b) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] /= b[i];
    return a;
}
template <std::floating_point T, std::size_t N>
constexpr T Dot(Vector<T, N> a, Vector<T, N> b) noexcept {
    if constexpr (N == 4) {
        return (a.x * b.x + a.y * b.y) + (a.z * b.z + a.w * b.w);
    } else {
        T sum = a[0] * b[0];
        for (std::size_t i = 1; i < N; ++i) sum += a[i] * b[i];
        return sum;
    }
}
template <std::floating_point T> constexpr T Cross(Vector<T, 2> a, Vector<T, 2> b) noexcept {
    return a.x * b.y - a.y * b.x;
}
template <std::floating_point T>
constexpr Vector<T, 3> Cross(Vector<T, 3> a, Vector<T, 3> b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
template <std::floating_point T> constexpr Vector<T, 2> Perpendicular(Vector<T, 2> v) noexcept {
    return {-v.y, v.x};
}
template <std::floating_point T, std::size_t N> constexpr T LengthSquared(Vector<T, N> v) noexcept {
    return Dot(v, v);
}
template <std::floating_point T, std::size_t N> bool IsFinite(Vector<T, N> v) noexcept {
    for (std::size_t i = 0; i < N; ++i) if (!IsFinite(v[i])) return false;
    return true;
}

namespace detail {
template <std::floating_point T, std::size_t N> constexpr T MaxAbs(Vector<T, N> v) noexcept {
    T scale{};
    for (std::size_t i = 0; i < N; ++i) scale = Max(scale, Abs(v[i]));
    return scale;
}
}

template <std::floating_point T, std::size_t N> T Length(Vector<T, N> v) noexcept {
    if (!IsFinite(v)) return std::sqrt(LengthSquared(v));
    const T scale = detail::MaxAbs(v);
    if (scale == T(0)) return T(0);
    return scale * std::sqrt(LengthSquared(v / scale));
}
template <std::floating_point T, std::size_t N> T Distance(Vector<T, N> a, Vector<T, N> b) noexcept {
    return Length(a - b);
}

template <std::floating_point T, std::size_t N>
[[nodiscard]] std::optional<Vector<T, N>> TryNormalize(Vector<T, N> v) noexcept {
    if (!IsFinite(v)) return std::nullopt;
    const T scale = detail::MaxAbs(v);
    if (scale == T(0)) return std::nullopt;
    v = v / scale;
    return v / std::sqrt(LengthSquared(v));
}
template <std::floating_point T, std::size_t N>
Vector<T, N> NormalizedOr(Vector<T, N> v, Vector<T, N> fallback) noexcept {
    return TryNormalize(v).value_or(fallback);
}

template <std::floating_point T, std::size_t N>
[[nodiscard]] std::optional<Vector<T, N>> TryProject(Vector<T, N> value, Vector<T, N> axis) noexcept {
    const auto unit = TryNormalize(axis);
    if (!unit || !IsFinite(value)) return std::nullopt;
    const T scale = detail::MaxAbs(value);
    if (scale == T(0)) return Vector<T, N>{};
    const auto result = (*unit * Dot(value / scale, *unit)) * scale;
    if (!IsFinite(result)) return std::nullopt;
    return result;
}

template <std::floating_point T, std::size_t N>
[[nodiscard]] std::optional<Vector<T, N>> TryReject(Vector<T, N> value, Vector<T, N> axis) noexcept {
    const auto projection = TryProject(value, axis);
    if (!projection) return std::nullopt;
    const auto result = value - *projection;
    if (!IsFinite(result)) return std::nullopt;
    return result;
}

template <std::floating_point T, std::size_t N>
[[nodiscard]] std::optional<Vector<T, N>> TryReflect(Vector<T, N> value, Vector<T, N> normal) noexcept {
    const auto unit = TryNormalize(normal);
    if (!unit || !IsFinite(value)) return std::nullopt;
    const T scale = detail::MaxAbs(value);
    if (scale == T(0)) return Vector<T, N>{};
    const auto v = value / scale;
    const auto result = (v - *unit * (T(2) * Dot(v, *unit))) * scale;
    if (!IsFinite(result)) return std::nullopt;
    return result;
}

template <std::floating_point T, std::size_t N>
[[nodiscard]] std::optional<T> TryAngleBetween(Vector<T, N> a, Vector<T, N> b) noexcept {
    const auto u = TryNormalize(a);
    const auto v = TryNormalize(b);
    if (!u || !v) return std::nullopt;
    return T(2) * std::atan2(Length(*u - *v), Length(*u + *v));
}

template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> Min(Vector<T, N> a, Vector<T, N> b) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] = Min(a[i], b[i]);
    return a;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> Max(Vector<T, N> a, Vector<T, N> b) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] = Max(a[i], b[i]);
    return a;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> Clamp(Vector<T, N> value, Vector<T, N> lower, Vector<T, N> upper) noexcept {
    for (std::size_t i = 0; i < N; ++i) value[i] = Clamp(value[i], lower[i], upper[i]);
    return value;
}
template <std::floating_point T, std::size_t N>
constexpr Vector<T, N> Lerp(Vector<T, N> a, Vector<T, N> b, std::type_identity_t<T> t) noexcept {
    for (std::size_t i = 0; i < N; ++i) a[i] = Lerp(a[i], b[i], t);
    return a;
}

constexpr DVec3 ToDouble(Vec3 value) noexcept { return {value.x, value.y, value.z}; }
[[nodiscard]] inline std::optional<Vec3> TryToFloat(DVec3 v) noexcept {
    if (!IsFinite(v) || detail::MaxAbs(v) > (std::numeric_limits<float>::max)()) return std::nullopt;
    return Vec3{static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

struct OrthonormalBasis { Vec3 forward, left, up; };
[[nodiscard]] inline std::optional<OrthonormalBasis> TryOrthonormalBasis(Vec3 forward, Vec3 upHint) noexcept {
    const auto f = TryNormalize(ToDouble(forward));
    const auto u = TryNormalize(ToDouble(upHint));
    if (!f || !u) return std::nullopt;
    const auto cross = Cross(*u, *f);
    if (Length(cross) <= 1e-7) return std::nullopt;
    const auto l = *TryNormalize(cross);
    return OrthonormalBasis{*TryToFloat(*f), *TryToFloat(l), *TryToFloat(Cross(*f, l))};
}
}
