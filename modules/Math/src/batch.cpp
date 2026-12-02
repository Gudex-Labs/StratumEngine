#include <stratum/math/batch.hpp>

#include "internal.hpp"

#if !defined(STRATUM_MATH_FORCE_SCALAR) && (defined(_M_X64) || defined(__SSE2__))
#define STRATUM_HAVE_SSE2 1
#include <cstring>
#include <emmintrin.h>
#endif

namespace stratum::math {
bool HasSse2Batch() noexcept {
#ifdef STRATUM_HAVE_SSE2
    return true;
#else
    return false;
#endif
}

bool Dot4BatchSse2(std::span<const Vec4> a, std::span<const Vec4> b, std::span<float> out) noexcept {
#ifdef STRATUM_HAVE_SSE2
    if (a.size() != b.size() || a.size() != out.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        __m128 left, right;
        std::memcpy(&left, &a[i], sizeof(left));
        std::memcpy(&right, &b[i], sizeof(right));
        const auto p = _mm_mul_ps(left, right);
        const auto pairs = _mm_add_ps(p, _mm_shuffle_ps(p, p, _MM_SHUFFLE(2, 3, 0, 1)));
        out[i] = _mm_cvtss_f32(_mm_add_ss(pairs, _mm_movehl_ps(pairs, pairs)));
    }
    return true;
#else
    return Dot4BatchScalar(a, b, out);
#endif
}

bool Multiply4BatchSse2(std::span<const Mat4> a, std::span<const Mat4> b, std::span<Mat4> out) noexcept {
#ifdef STRATUM_HAVE_SSE2
    if (!detail::ValidMatrixBatch(a,b,out)) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto a0 = _mm_loadu_ps(a[i].data());
        const auto a1 = _mm_loadu_ps(a[i].data() + 4);
        const auto a2 = _mm_loadu_ps(a[i].data() + 8);
        const auto a3 = _mm_loadu_ps(a[i].data() + 12);
        for (std::size_t col = 0; col < 4; ++col) {
            const auto coefficients = _mm_loadu_ps(b[i].data() + 4 * col);
            const auto c0 = _mm_mul_ps(a0, _mm_shuffle_ps(coefficients, coefficients, _MM_SHUFFLE(0, 0, 0, 0)));
            const auto c1 = _mm_mul_ps(a1, _mm_shuffle_ps(coefficients, coefficients, _MM_SHUFFLE(1, 1, 1, 1)));
            const auto c2 = _mm_mul_ps(a2, _mm_shuffle_ps(coefficients, coefficients, _MM_SHUFFLE(2, 2, 2, 2)));
            const auto c3 = _mm_mul_ps(a3, _mm_shuffle_ps(coefficients, coefficients, _MM_SHUFFLE(3, 3, 3, 3)));
            const auto result = _mm_add_ps(_mm_add_ps(_mm_add_ps(c0, c1), c2), c3);
            _mm_storeu_ps(out[i].data() + 4 * col, result);
        }
    }
    return true;
#else
    return Multiply4BatchScalar(a, b, out);
#endif
}
}
