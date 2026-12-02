#include <stratum/math/transform.hpp>

#include "internal.hpp"

namespace stratum::math {
std::optional<Mat4> TryToMatrix(const Transform& transform) noexcept {
    if (!IsFinite(transform.position) || !IsFinite(transform.scale)) return std::nullopt;
    auto rotation = TryToMatrix(transform.orientation);
    if (!rotation) return std::nullopt;
    for (std::size_t col = 0; col < 3; ++col) {
        for (std::size_t row = 0; row < 3; ++row) {
            const double entry = static_cast<double>((*rotation)(row, col)) * transform.scale[col];
            if (!detail::FitsFloat(entry)) return std::nullopt;
            (*rotation)(row, col) = static_cast<float>(entry);
        }
    }
    return FromLinear(*rotation, transform.position);
}

std::optional<Mat4> TryComposeAffine(const Transform& parent, const Transform& local) noexcept {
    const auto p = TryToMatrix(parent);
    const auto l = TryToMatrix(local);
    if (!p || !l) return std::nullopt;
    auto result = Mat4::Identity();
    for (std::size_t col = 0; col < 4; ++col) {
        const auto v = l->Column(col);
        const auto transformed = detail::MultiplyWide(*p, {v.x, v.y, v.z, v.w});
        const auto xyz = TryToFloat({transformed.x, transformed.y, transformed.z});
        if (!xyz) return std::nullopt;
        for (std::size_t row = 0; row < 3; ++row) result(row, col) = (*xyz)[row];
    }
    return result;
}

std::optional<Mat4> TryInverseMatrix(const Transform& transform) noexcept {
    const auto matrix = TryToMatrix(transform);
    Mat4 inverse;
    return matrix && TryInverseAffine(*matrix, inverse) ? std::optional{inverse} : std::nullopt;
}

std::optional<Transform> TryDecomposeTRS(const Mat4& affine) noexcept {
    constexpr double tolerance = 2e-5;
    if (!IsAffine(affine)) return std::nullopt;
    const auto linear = LinearPart(affine);
    auto scale = DVec3{};
    Mat3 rotation;
    for (std::size_t col = 0; col < 3; ++col) {
        const auto v = ToDouble(linear.Column(col));
        scale[col] = Length(v);
        if (scale[col] == 0 || !detail::FitsFloat(scale[col])) return std::nullopt;
        const auto unit = v / scale[col];
        for (std::size_t row = 0; row < 3; ++row) rotation(row, col) = static_cast<float>(unit[row]);
    }
    if (Determinant(rotation) < 0) {
        scale.x = -scale.x;
        for (std::size_t row = 0; row < 3; ++row) rotation(row, 0) = -rotation(row, 0);
    }
    const auto orientation = TryFromMatrix(rotation);
    const auto floatScale = TryToFloat(scale);
    if (!orientation || !floatScale) return std::nullopt;
    Transform result{{affine(0, 3), affine(1, 3), affine(2, 3)}, *orientation, *floatScale};
    const auto reconstructed = TryToMatrix(result);
    if (!reconstructed) return std::nullopt;
    for (std::size_t col = 0; col < 3; ++col)
        for (std::size_t row = 0; row < 3; ++row)
            if (Abs(static_cast<double>((*reconstructed)(row, col)) - affine(row, col)) >
                tolerance * Abs(scale[col])) return std::nullopt;
    return result;
}

std::optional<Transform> TryComposeTRS(const Transform& parent, const Transform& local) noexcept {
    const auto affine = TryComposeAffine(parent, local);
    return affine ? TryDecomposeTRS(*affine) : std::nullopt;
}
std::optional<Vec3> TryTransformPoint(const Transform& transform, Vec3 point) noexcept {
    const auto affine = TryToMatrix(transform);
    return affine ? TryTransformPointAffine(*affine, point) : std::nullopt;
}
std::optional<Vec3> TryTransformDirection(const Transform& transform, Vec3 direction) noexcept {
    const auto affine = TryToMatrix(transform);
    return affine ? TryTransformDirection(*affine, direction) : std::nullopt;
}
std::optional<Vec3> TryTransformNormal(const Transform& transform, Vec3 normal) noexcept {
    const auto affine = TryToMatrix(transform);
    if (!affine || !IsFinite(normal)) return std::nullopt;
    const auto normalMatrix = TryNormalMatrix(*affine);
    if (!normalMatrix) return std::nullopt;
    const auto transformed = detail::MultiplyWide(FromLinear(*normalMatrix),
                                                  {normal.x, normal.y, normal.z, 0});
    const auto unit = TryNormalize(DVec3{transformed.x, transformed.y, transformed.z});
    return unit ? TryToFloat(*unit) : std::nullopt;
}
std::optional<Vec3> TryToWorldPoint(const Mat4& localToWorld, Vec3 local) noexcept {
    return TryTransformPointAffine(localToWorld, local);
}
std::optional<Vec3> TryToLocalPoint(const Mat4& localToWorld, Vec3 world) noexcept {
    if (!IsAffine(localToWorld) || !IsFinite(world)) return std::nullopt;
    const auto inverse = detail::TryInverseWide(localToWorld);
    if (!inverse) return std::nullopt;
    DVec3 result;
    for (std::size_t row = 0; row < 3; ++row)
        result[row] = (*inverse)[row][0] * world.x + (*inverse)[row][1] * world.y +
                      (*inverse)[row][2] * world.z + (*inverse)[row][3];
    return TryToFloat(result);
}
}
