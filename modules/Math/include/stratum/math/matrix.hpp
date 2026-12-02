#pragma once

#include <stratum/math/vector.hpp>

#include <array>

namespace stratum::math {
template <std::size_t N> class Matrix {
    static_assert(N == 3 || N == 4);

public:
    constexpr Matrix() noexcept = default;
    constexpr explicit Matrix(std::array<float, N * N> columnMajor) noexcept : values_(columnMajor) {}

    static constexpr Matrix Zero() noexcept { return {}; }
    static constexpr Matrix Identity() noexcept {
        Matrix result;
        for (std::size_t i = 0; i < N; ++i) result(i, i) = 1;
        return result;
    }

    constexpr float& operator()(std::size_t row, std::size_t column) {
        return values_[Index(row, column)];
    }
    constexpr const float& operator()(std::size_t row, std::size_t column) const {
        return values_[Index(row, column)];
    }
    constexpr float* data() noexcept { return values_.data(); }
    constexpr const float* data() const noexcept { return values_.data(); }
    constexpr Vector<float, N> Row(std::size_t row) const {
        Vector<float, N> result;
        for (std::size_t col = 0; col < N; ++col) result[col] = (*this)(row, col);
        return result;
    }
    constexpr Vector<float, N> Column(std::size_t column) const {
        Vector<float, N> result;
        for (std::size_t row = 0; row < N; ++row) result[row] = (*this)(row, column);
        return result;
    }
    constexpr bool operator==(const Matrix&) const = default;

private:
    static constexpr std::size_t Index(std::size_t row, std::size_t column) {
        if (row >= N || column >= N) throw std::out_of_range("Matrix index");
        return N * column + row;
    }

    std::array<float, N * N> values_{};
};

using Mat3 = Matrix<3>;
using Mat4 = Matrix<4>;

static_assert(sizeof(Mat3) == 36 && sizeof(Mat4) == 64);
static_assert(alignof(Mat3) == alignof(float) && alignof(Mat4) == alignof(float));
static_assert(std::is_standard_layout_v<Mat3> && std::is_trivially_copyable_v<Mat3>);
static_assert(std::is_standard_layout_v<Mat4> && std::is_trivially_copyable_v<Mat4>);

template <std::size_t N> constexpr Matrix<N> operator+(Matrix<N> a, const Matrix<N>& b) noexcept {
    for (std::size_t i = 0; i < N * N; ++i) a.data()[i] += b.data()[i];
    return a;
}
template <std::size_t N> constexpr Matrix<N> operator*(Matrix<N> a, float factor) noexcept {
    for (std::size_t i = 0; i < N * N; ++i) a.data()[i] *= factor;
    return a;
}
template <std::size_t N> constexpr Matrix<N> operator*(float factor, Matrix<N> a) noexcept {
    return a * factor;
}
template <std::size_t N>
constexpr Vector<float, N> operator*(const Matrix<N>& matrix, Vector<float, N> v) noexcept {
    const auto* columns = matrix.data();
    Vector<float, N> result;
    for (std::size_t row = 0; row < N; ++row) {
        float sum = columns[row] * v.x + columns[N + row] * v.y;
        sum += columns[2 * N + row] * v.z;
        if constexpr (N == 4) sum += columns[3 * N + row] * v.w;
        result[row] = sum;
    }
    return result;
}
template <std::size_t N>
constexpr Matrix<N> operator*(const Matrix<N>& a, const Matrix<N>& b) noexcept {
    Matrix<N> result;
    const auto* left = a.data();
    const auto* right = b.data();
    auto* output = result.data();
    for (std::size_t col = 0; col < N; ++col) {
        const auto* coefficients = right + N * col;
        for (std::size_t row = 0; row < N; ++row) {
            float sum = left[row] * coefficients[0] + left[N + row] * coefficients[1];
            sum += left[2 * N + row] * coefficients[2];
            if constexpr (N == 4) sum += left[3 * N + row] * coefficients[3];
            output[N * col + row] = sum;
        }
    }
    return result;
}
template <std::size_t N> constexpr Matrix<N> Transpose(const Matrix<N>& matrix) noexcept {
    Matrix<N> result;
    for (std::size_t col = 0; col < N; ++col)
        for (std::size_t row = 0; row < N; ++row) result(row, col) = matrix(col, row);
    return result;
}
template <std::size_t N> bool IsFinite(const Matrix<N>& matrix) noexcept {
    for (std::size_t i = 0; i < N * N; ++i) if (!IsFinite(matrix.data()[i])) return false;
    return true;
}

constexpr Mat3 LinearPart(const Mat4& matrix) noexcept {
    Mat3 result;
    for (std::size_t col = 0; col < 3; ++col)
        for (std::size_t row = 0; row < 3; ++row) result(row, col) = matrix(row, col);
    return result;
}
constexpr Mat4 FromLinear(const Mat3& linear, Vec3 translation = {}) noexcept {
    auto result = Mat4::Identity();
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t col = 0; col < 3; ++col) result(row, col) = linear(row, col);
        result(row, 3) = translation[row];
    }
    return result;
}
constexpr Mat4 Translation(Vec3 t) noexcept { return FromLinear(Mat3::Identity(), t); }
constexpr Mat4 Scale(Vec3 s) noexcept {
    return FromLinear(Mat3({s.x, 0, 0, 0, s.y, 0, 0, 0, s.z}));
}

Mat3 RotationX(float radians) noexcept;
Mat3 RotationY(float radians) noexcept;
Mat3 RotationZ(float radians) noexcept;

inline bool IsAffine(const Mat4& m) noexcept {
    return m(3, 0) == 0 && m(3, 1) == 0 && m(3, 2) == 0 && m(3, 3) == 1 && IsFinite(m);
}
constexpr Vec3 TransformPointAffine(const Mat4& matrix, Vec3 point) noexcept {
    const auto out = matrix * Vec4{point.x, point.y, point.z, 1};
    return {out.x, out.y, out.z};
}
constexpr Vec3 TransformDirection(const Mat4& matrix, Vec3 direction) noexcept {
    return LinearPart(matrix) * direction;
}
[[nodiscard]] std::optional<Vec3> TryTransformPointAffine(const Mat4& matrix, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryTransformDirection(const Mat4& matrix, Vec3 direction) noexcept;

double Determinant(const Mat3& matrix) noexcept;
double Determinant(const Mat4& matrix) noexcept;
[[nodiscard]] bool TryInverse(const Mat3& matrix, Mat3& out) noexcept;
[[nodiscard]] bool TryInverse(const Mat4& matrix, Mat4& out) noexcept;
[[nodiscard]] bool TryInverseAffine(const Mat4& matrix, Mat4& out) noexcept;
[[nodiscard]] std::optional<Mat3> TryNormalMatrix(const Mat4& matrix) noexcept;
}
