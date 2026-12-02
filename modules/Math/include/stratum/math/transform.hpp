#pragma once

#include <stratum/math/quaternion.hpp>

namespace stratum::math {
struct Transform {
    Vec3 position{};
    Quaternion orientation{};
    Vec3 scale{1, 1, 1};
};

[[nodiscard]] std::optional<Mat4> TryToMatrix(const Transform& transform) noexcept;
[[nodiscard]] std::optional<Mat4> TryComposeAffine(const Transform& parent, const Transform& local) noexcept;
[[nodiscard]] std::optional<Mat4> TryInverseMatrix(const Transform& transform) noexcept;
[[nodiscard]] std::optional<Transform> TryDecomposeTRS(const Mat4& affine) noexcept;
[[nodiscard]] std::optional<Transform> TryComposeTRS(const Transform& parent, const Transform& local) noexcept;

[[nodiscard]] std::optional<Vec3> TryTransformPoint(const Transform& transform, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryTransformDirection(const Transform& transform, Vec3 direction) noexcept;
[[nodiscard]] std::optional<Vec3> TryTransformNormal(const Transform& transform, Vec3 normal) noexcept;
[[nodiscard]] std::optional<Vec3> TryToWorldPoint(const Mat4& localToWorld, Vec3 local) noexcept;
[[nodiscard]] std::optional<Vec3> TryToLocalPoint(const Mat4& localToWorld, Vec3 world) noexcept;
}
