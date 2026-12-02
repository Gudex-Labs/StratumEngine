#pragma once

#include <stratum/math/matrix.hpp>

#include <span>

namespace stratum::math {
bool HasSse2Batch() noexcept;

// Lengths must match. For matrix batches an output may replace an entire input span.
[[nodiscard]] bool Dot4BatchScalar(std::span<const Vec4> a, std::span<const Vec4> b,
                                   std::span<float> out) noexcept;
[[nodiscard]] bool Dot4BatchSse2(std::span<const Vec4> a, std::span<const Vec4> b,
                                 std::span<float> out) noexcept;
[[nodiscard]] bool Multiply4BatchScalar(std::span<const Mat4> a, std::span<const Mat4> b,
                                        std::span<Mat4> out) noexcept;
[[nodiscard]] bool Multiply4BatchSse2(std::span<const Mat4> a, std::span<const Mat4> b,
                                      std::span<Mat4> out) noexcept;
}
