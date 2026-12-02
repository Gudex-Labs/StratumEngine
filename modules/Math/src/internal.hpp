#pragma once

#include <stratum/math/matrix.hpp>

#include <array>
#include <functional>
#include <limits>
#include <span>

namespace stratum::math::detail {
inline bool FitsFloat(double x) noexcept {
    return IsFinite(x) && Abs(x) <= std::numeric_limits<float>::max();
}

inline bool ValidMatrixBatch(std::span<const Mat4> a, std::span<const Mat4> b,
                             std::span<Mat4> out) noexcept {
    if (a.size() != b.size() || a.size() != out.size()) return false;
    if (out.empty()) return true;
    const auto partialOverlap = [&](std::span<const Mat4> input) {
        const std::less<const Mat4*> before;
        return input.data() != out.data() &&
               before(input.data(), out.data() + out.size()) &&
               before(out.data(), input.data() + input.size());
    };
    return !partialOverlap(a) && !partialOverlap(b);
}
using Wide4 = Vector<double, 4>;
using WideMatrix4 = std::array<std::array<double, 4>, 4>;

inline Wide4 MultiplyWide(const Mat4& matrix, Wide4 v) noexcept {
    Wide4 result;
    for (std::size_t row = 0; row < 4; ++row)
        for (std::size_t col = 0; col < 4; ++col)
            result[row] += static_cast<double>(matrix(row, col)) * v[col];
    return result;
}

[[nodiscard]] std::optional<WideMatrix4> TryInverseWide(const Mat4& matrix) noexcept;
}
