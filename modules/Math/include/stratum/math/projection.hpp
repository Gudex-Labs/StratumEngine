#pragma once

#include <stratum/math/geometry.hpp>

namespace stratum::math {
struct Viewport {
    float left{}, top{}, width{}, height{};
};
struct ProjectedPoint {
    Vec3 pixelDepth{};
    bool insideClip{};
};

[[nodiscard]] std::optional<Mat4> TryLookAtRH(Vec3 eye, Vec3 target, Vec3 upHint) noexcept;
[[nodiscard]] std::optional<Mat4> TryPerspectiveRH_NO(float verticalFov, float aspect,
                                                     float nearCm, float farCm) noexcept;
[[nodiscard]] std::optional<Mat4> TryOrthographicRH_NO(float left, float right, float bottom, float top,
                                                      float nearCm, float farCm) noexcept;
[[nodiscard]] std::optional<Vec3> TryProjectPoint(const Mat4& matrix, Vec3 point) noexcept;
[[nodiscard]] std::optional<ProjectedPoint> TryProject(Vec3 world, const Mat4& viewProjection,
                                                       Viewport viewport) noexcept;
[[nodiscard]] std::optional<Vec3> TryUnproject(Vec3 pixelDepth, const Mat4& viewProjection,
                                               Viewport viewport) noexcept;
[[nodiscard]] std::optional<Ray> TryScreenRay(Vec2 pixel, const Mat4& viewProjection,
                                              Viewport viewport) noexcept;
}
