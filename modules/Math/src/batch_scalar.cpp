#include <stratum/math/batch.hpp>

#include "internal.hpp"

namespace stratum::math {
bool Dot4BatchScalar(std::span<const Vec4> a, std::span<const Vec4> b, std::span<float> out) noexcept {
    if (a.size() != b.size() || a.size() != out.size()) return false;
#if defined(_MSC_VER)
#pragma loop(no_vector)
#endif
    for (std::size_t i = 0; i < a.size(); ++i) out[i] = Dot(a[i], b[i]);
    return true;
}
bool Multiply4BatchScalar(std::span<const Mat4> a, std::span<const Mat4> b, std::span<Mat4> out) noexcept {
    if (!detail::ValidMatrixBatch(a,b,out)) return false;
#if defined(_MSC_VER)
#pragma loop(no_vector)
#endif
    for (std::size_t i = 0; i < a.size(); ++i) out[i] = a[i] * b[i];
    return true;
}
}
