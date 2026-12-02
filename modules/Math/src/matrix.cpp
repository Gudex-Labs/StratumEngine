#include "internal.hpp"

#include <algorithm>

namespace stratum::math {
namespace {
constexpr double minPivot = 1e-7;
constexpr double residualTolerance = 8e-6;

template <std::size_t N>
using WideMatrix = std::array<std::array<double, N>, N>;

template <std::size_t N, class A, class B>
bool HasInverseResidual(const A& a, const B& b) noexcept {
    for (std::size_t row = 0; row < N; ++row) {
        for (std::size_t col = 0; col < N; ++col) {
            double product{};
            double magnitude{};
            for (std::size_t k = 0; k < N; ++k) {
                const double term = a(row, k) * b(k, col);
                product += term;
                magnitude += Abs(term);
            }
            const double residual = Abs(product - (row == col ? 1.0 : 0.0));
            if (!IsFinite(magnitude) || !IsFinite(residual) ||
                residual > residualTolerance * Max(1.0, magnitude)) return false;
        }
    }
    return true;
}

template <std::size_t N>
std::optional<WideMatrix<N>> Invert(const Matrix<N>& matrix) noexcept {
    if (!IsFinite(matrix)) return std::nullopt;
    std::array<std::array<double, 2 * N>, N> rows{};
    std::array<double, N> scales{};
    for (std::size_t row = 0; row < N; ++row) {
        for (std::size_t col = 0; col < N; ++col) {
            rows[row][col] = matrix(row, col);
            scales[row] = Max(scales[row], Abs(rows[row][col]));
        }
        if (scales[row] == 0) return std::nullopt;
        rows[row][row + N] = 1;
    }

    for (std::size_t col = 0; col < N; ++col) {
        std::size_t pivot = col;
        double best{};
        for (std::size_t row = col; row < N; ++row) {
            const double ratio = Abs(rows[row][col]) / scales[row];
            if (ratio > best) {
                best = ratio;
                pivot = row;
            }
        }
        if (best <= minPivot) return std::nullopt;
        std::swap(rows[col], rows[pivot]);
        std::swap(scales[col], scales[pivot]);
        const double divisor = rows[col][col];
        for (double& value : rows[col]) value /= divisor;
        for (std::size_t row = 0; row < N; ++row) {
            if (row == col) continue;
            const double factor = rows[row][col];
            for (std::size_t j = 0; j < 2 * N; ++j) rows[row][j] -= factor * rows[col][j];
        }
    }
    WideMatrix<N> result{};
    for (std::size_t row = 0; row < N; ++row)
        for (std::size_t col = 0; col < N; ++col) result[row][col] = rows[row][N + col];
    return result;
}

std::optional<WideMatrix<4>> InvertAffine(const Mat4& matrix) noexcept {
    const auto linear = Invert(LinearPart(matrix));
    if (!linear) return std::nullopt;
    WideMatrix<4> result{};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t col = 0; col < 3; ++col) {
            result[row][col] = (*linear)[row][col];
            result[row][3] -= (*linear)[row][col] * matrix(col, 3);
        }
    }
    result[3][3] = 1;
    return result;
}

template <std::size_t N>
bool StoreInverse(const Matrix<N>& matrix, const WideMatrix<N>& wide, Matrix<N>& out) noexcept {
    Matrix<N> candidate;
    for (std::size_t row = 0; row < N; ++row) {
        for (std::size_t col = 0; col < N; ++col) {
            if (!detail::FitsFloat(wide[row][col])) return false;
            candidate(row, col) = static_cast<float>(wide[row][col]);
        }
    }
    const auto a = [&](std::size_t r, std::size_t c) { return static_cast<double>(matrix(r, c)); };
    const auto b = [&](std::size_t r, std::size_t c) { return static_cast<double>(candidate(r, c)); };
    if (!HasInverseResidual<N>(a, b) || !HasInverseResidual<N>(b, a)) return false;
    out = candidate;
    return true;
}

template <std::size_t N>
double DeterminantImpl(const Matrix<N>& matrix) noexcept {
    if (!IsFinite(matrix)) return std::numeric_limits<double>::quiet_NaN();
    WideMatrix<N> rows{};
    for (std::size_t row = 0; row < N; ++row)
        for (std::size_t col = 0; col < N; ++col) rows[row][col] = matrix(row, col);

    double result = 1;
    for (std::size_t col = 0; col < N; ++col) {
        std::size_t pivot = col;
        for (std::size_t row = col + 1; row < N; ++row)
            if (Abs(rows[row][col]) > Abs(rows[pivot][col])) pivot = row;
        if (rows[pivot][col] == 0) return 0;
        if (pivot != col) {
            std::swap(rows[col], rows[pivot]);
            result = -result;
        }
        result *= rows[col][col];
        for (std::size_t row = col + 1; row < N; ++row) {
            const double factor = rows[row][col] / rows[col][col];
            for (std::size_t j = col + 1; j < N; ++j) rows[row][j] -= factor * rows[col][j];
        }
    }
    return result;
}
}

std::optional<detail::WideMatrix4> detail::TryInverseWide(const Mat4& matrix) noexcept {
    const auto inverse = IsAffine(matrix) ? InvertAffine(matrix) : Invert(matrix);
    if (!inverse) return std::nullopt;
    const auto a = [&](std::size_t r, std::size_t c) { return static_cast<double>(matrix(r, c)); };
    const auto b = [&](std::size_t r, std::size_t c) { return (*inverse)[r][c]; };
    if (!HasInverseResidual<4>(a, b) || !HasInverseResidual<4>(b, a)) return std::nullopt;
    return inverse;
}

Mat3 RotationX(float radians) noexcept {
    const float c = std::cos(radians), s = std::sin(radians);
    return Mat3({1, 0, 0, 0, c, s, 0, -s, c});
}
Mat3 RotationY(float radians) noexcept {
    const float c = std::cos(radians), s = std::sin(radians);
    return Mat3({c, 0, -s, 0, 1, 0, s, 0, c});
}
Mat3 RotationZ(float radians) noexcept {
    const float c = std::cos(radians), s = std::sin(radians);
    return Mat3({c, s, 0, -s, c, 0, 0, 0, 1});
}

std::optional<Vec3> TryTransformPointAffine(const Mat4& matrix, Vec3 point) noexcept {
    if (!IsAffine(matrix) || !IsFinite(point)) return std::nullopt;
    const auto out = detail::MultiplyWide(matrix, {point.x, point.y, point.z, 1});
    return TryToFloat({out.x, out.y, out.z});
}
std::optional<Vec3> TryTransformDirection(const Mat4& matrix, Vec3 direction) noexcept {
    if (!IsAffine(matrix) || !IsFinite(direction)) return std::nullopt;
    const auto out = detail::MultiplyWide(matrix, {direction.x, direction.y, direction.z, 0});
    return TryToFloat({out.x, out.y, out.z});
}

double Determinant(const Mat3& matrix) noexcept { return DeterminantImpl(matrix); }
double Determinant(const Mat4& matrix) noexcept { return DeterminantImpl(matrix); }

bool TryInverse(const Mat3& matrix, Mat3& out) noexcept {
    const auto inverse = Invert(matrix);
    return inverse && StoreInverse(matrix, *inverse, out);
}
bool TryInverse(const Mat4& matrix, Mat4& out) noexcept {
    const auto inverse = detail::TryInverseWide(matrix);
    return inverse && StoreInverse(matrix, *inverse, out);
}
bool TryInverseAffine(const Mat4& matrix, Mat4& out) noexcept {
    return IsAffine(matrix) && TryInverse(matrix, out);
}
std::optional<Mat3> TryNormalMatrix(const Mat4& matrix) noexcept {
    Mat3 inverse;
    if (!IsAffine(matrix) || !TryInverse(LinearPart(matrix), inverse)) return std::nullopt;
    return Transpose(inverse);
}
}
