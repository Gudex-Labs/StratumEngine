#include "test.hpp"

#include <algorithm>

namespace stratum::math::test {
namespace {
template <std::size_t N>
double Compare(Check& c, const Matrix<N>& a, const Matrix<N>& b, std::string_view label,
               double absolute = absTol, double relative = relTol) {
    double maximum = 0;
    for (std::size_t i = 0; i < N*N; ++i)
        maximum = std::max(maximum, c.Near(a.data()[i], b.data()[i], label, absolute, relative));
    return maximum;
}
template <std::size_t N>
double Residual(Check& c, const Matrix<N>& a, const Matrix<N>& b, double tolerance) {
    double maximum = 0;
    for (std::size_t i = 0; i < N; ++i) {
        for (std::size_t j = 0; j < N; ++j) {
            double sum = 0;
            for (std::size_t k = 0; k < N; ++k) sum += static_cast<double>(a(i,k)) * b(k,j);
            maximum = std::max(maximum, c.Near(sum, i == j ? 1 : 0, "inverse residual", tolerance, 0));
        }
    }
    return maximum;
}
}

void Matrices(Check& c) {
    constexpr Mat3 sample({1,2,3,4,5,6,7,8,9});
    static_assert(sample(0, 2) == 7 && sample.data()[5] == 6 && sample.Row(1) == Vec3{2,5,8} &&
                  sample.Column(1) == Vec3{4,5,6});
    static_assert(Transpose(sample).Column(1) == sample.Row(1));
    static_assert(sample + Mat3::Zero() == sample && 0 * sample == Mat3::Zero());
    c.That(LinearPart(FromLinear(sample)) == sample, "Mat3/4 layout round-trip");
    c.Near(RotationX(HalfPi<float>) * Left, Up, "positive roll");
    c.Near(RotationY(HalfPi<float>) * Forward, -Up, "positive pitch");
    c.Near(RotationZ(HalfPi<float>) * Forward, Left, "positive yaw");
    constexpr auto t = Translation({10,20,30});
    constexpr auto s = Scale({2,3,4});
    constexpr auto m = t * s;
    static_assert(m.data()[12] == 10 && m.data()[13] == 20 && m.data()[14] == 30 && m.data()[15] == 1);
    c.That(m != s*t && TransformPointAffine(m, Forward) == Vec3{12,20,30} &&
           TransformDirection(m, Forward) == Vec3{2,0,0}, "apply right-hand matrix first");
    // Simulate GLSL's column-major read from the exact uploaded flat buffer.
    const Vec4 v{2,-3,5,1};
    const float* const upload = m.data();
    Vec4 expected;
    for (std::size_t row=0; row<4; ++row)
        for (std::size_t col=0; col<4; ++col) expected[row] += upload[4*col+row] * v[col];
    c.That(m*v == expected && expected == Vec4{14,11,50,1}, "GPU-independent layout fixture");
    c.That(!IsAffine(Mat4{}) && !TryTransformPointAffine(Mat4{}, Forward), "affine row check");
    try {
        (void)m(0, 4);
        c.Fail("matrix index should throw");
    } catch (const std::out_of_range&) {}
}

void Inverses(Check& c) {
    Mat4 inverse;
    Mat3 inverse3;
    c.That(TryInverse(Mat4::Identity(), inverse) && inverse == Mat4::Identity() &&
           TryInverse(Mat3::Identity(), inverse3) && inverse3 == Mat3::Identity(), "identity inverse");
    c.Near(Determinant(Mat4::Identity()), 1, "identity determinant");
    c.Near(Determinant(Scale({-2,3,4})), -24, "signed determinant");
    Mat4 dependent = Mat4::Identity();
    dependent(0, 1) = dependent(1, 0) = 1;
    const auto sentinel = Translation({77,88,99});
    inverse = sentinel;
    c.That(Determinant(dependent) == 0 && !TryInverse(dependent, inverse) && inverse == sentinel,
           "exact singular, invariant out");
    dependent(1, 1) = std::nextafter(1.0f, 0.0f);
    c.That(!TryInverse(dependent, inverse) && inverse == sentinel, "near singular relative to row");
    c.That(!TryInverse(LinearPart(dependent), inverse3) && inverse3 == Mat3::Identity(), "Mat3 failure");
    dependent(0, 0) = nan;
    c.That(std::isnan(Determinant(dependent)) && !TryInverse(dependent, inverse) && inverse == sentinel, "NaN rejected");
    c.That(!TryInverseAffine(Scale({1e-40f, 1, 1}), inverse) && inverse == sentinel,
           "unrepresentable inverse");
    for (const float s : {1e-20f, 1e20f}) {
        const auto matrix = Translation({100, -100, 100}) * Scale({s,s,s});
        c.That(TryInverseAffine(matrix, inverse), "uniform extreme inverse");
        c.Near(static_cast<double>(inverse(0, 0)) * s, 1, "extreme linear inverse");
        c.Near(static_cast<double>(inverse(0, 3)) / inverse(0, 0), -100, "extreme inverse translation");
        c.That(TryInverse(Mat4::Identity() * s, inverse), "extreme non-affine inverse");
        Residual(c, Mat4::Identity() * s, inverse, 1e-5);
    }

    Random rng(seed, 2);
    double left = 0, right = 0, linearError = 0;
    for (std::size_t i = 0; i < cases; ++i) {
        const auto p = UniformVec(rng, -100, 100), s = UniformVec(rng, 0.25f, 4);
        const float x = Uniform(rng, -3, 3), y = Uniform(rng, -3, 3), z = Uniform(rng, -3, 3);
        c.Case(i, p.x,p.y,p.z,s.x,s.y,s.z,x,y,z);
        const auto linear = RotationZ(z) * RotationY(y) * RotationX(x) * LinearPart(Scale(s));
        const auto m = FromLinear(linear, p);
        c.That(TryInverse(m, inverse) && TryInverse(linear, inverse3), "seeded invertible matrices");
        left = std::max(left, Residual(c, m, inverse, 1e-4));
        right = std::max(right, Residual(c, inverse, m, 1e-4));
        linearError = std::max(linearError, Residual(c, linear, inverse3, 1e-4));
        c.Near(Determinant(m), static_cast<double>(s.x)*s.y*s.z, "determinant scale reference");
        if (i % 4 == 0) {
            auto projective = m;
            projective(3, 3) = 2;
            c.That(TryInverse(projective, inverse) && !TryInverseAffine(projective, inverse), "general pivoting");
            left = std::max(left, Residual(c, projective, inverse, 1e-4));
            right = std::max(right, Residual(c, inverse, projective, 1e-4));
        }
    }
    Check::Metric("inverse", cases, "A_inv_max_abs", left);
    Check::Metric("inverse", cases, "inv_A_max_abs", right);
    Check::Metric("inverse", cases, "mat3_residual_max_abs", linearError);
}

void Trs(Check& c) {
    const auto yaw = c.Value(TryAxisAngle(Up, HalfPi<float>), "quarter turn");
    const Transform t{{10,20,30}, yaw, {2,3,4}};
    c.That(TryToMatrix(Transform{}) == Mat4::Identity(), "default identity");
    c.Near(c.Value(TryTransformPoint(t, Forward), "transform point"), Vec3{10,22,30}, "T*R*S");
    c.Near(c.Value(TryTransformDirection(t, Forward), "direction"), Vec3{0,2,0}, "no translation");
    const Vec3 n{1,1,0}, tangent{1,-1,0};
    const auto normal = c.Value(TryTransformNormal(t, n), "normal");
    c.Near(Dot(normal, c.Value(TryTransformDirection(t, tangent), "tangent")), 0, "normal orthogonal");
    const auto m = c.Value(TryToMatrix(t), "affine");
    c.Near(c.Value(TryToLocalPoint(m, Vec3{10,22,30}), "local"), Forward, "inverse world point");
    c.Near(c.Value(TryToWorldPoint(m, Forward), "world"), Vec3{10,22,30}, "world point");
    c.That(TryInverseMatrix(t).has_value(), "exact inverse matrix");
    const Transform degenerate{{}, {}, {0,1,1}};
    c.That(TryToMatrix(degenerate).has_value() && !TryInverseMatrix(degenerate) &&
           !TryTransformNormal(degenerate, Up) && !TryDecomposeTRS(*TryToMatrix(degenerate)),
           "zero scale affine, irreversible");
    auto nonAffine = m;
    nonAffine(3, 0) = 1e-7f;
    c.That(!TryDecomposeTRS(nonAffine), "reject malformed affine row");

    const Quaternion localRotation = c.Value(TryAxisAngle(Up, Pi<float>/4), "45 degrees");
    const Transform local{{1,0,0}, localRotation, {1,1,1}};
    const auto composed = c.Value(TryComposeAffine(t, local), "sheared composition kept");
    Compare(c, composed, m * c.Value(TryToMatrix(local), "local affine"), "hierarchy reference");
    c.That(!TryComposeTRS(t, local) && !TryDecomposeTRS(composed), "TRS not closed under shear");
    c.That(TryComposeTRS(Transform{{},yaw,{2,2,2}}, local).has_value(), "uniform parent composes");

    Random rng(seed, 3);
    double maximum = 0;
    for (std::size_t i = 0; i < cases; ++i) {
        const auto p = UniformVec(rng, -100000, 100000);
        auto s = UniformVec(rng, 0.25f, 4);
        if (i % 2 == 0) s.y = -s.y;
        if (i % 3 == 0) s.z = -s.z;
        const auto angles = UniformVec(rng, -3, 3);
        c.Case(i,p.x,p.y,p.z,s.x,s.y,s.z,angles.x,angles.y,angles.z);
        const auto q = c.Value(TryFromEuler({angles.x,angles.y,angles.z}), "rotation");
        const auto affine = c.Value(TryToMatrix(Transform{p,q,s}), "TRS affine");
        const auto decomp = c.Value(TryDecomposeTRS(affine), "recover TRS");
        c.That((decomp.scale.x < 0) == (s.y*s.z < 0) && decomp.scale.y > 0 && decomp.scale.z > 0,
               "reflection placed on X");
        const auto reference = FromLinear(RotationZ(angles.z) * RotationY(angles.y) *
            RotationX(angles.x) * LinearPart(Scale(s)), p);
        Compare(c, affine, reference, "independent ordered rotations");
        maximum = std::max(maximum, Compare(c, c.Value(TryToMatrix(decomp), "reconstruct"), affine,
                                           "TRS reconstruction", 2e-5, 2e-5));
    }
    Check::Metric("trs", cases, "reconstruction_max_abs", maximum);
}
}
