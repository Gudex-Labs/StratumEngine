#include "test.hpp"

#include <memory>

namespace stratum::math::test {
void Scalar(Check& c) {
    static_assert(Lerp(1.0f, 3.0f, 0.5f) == 2);
    static_assert(Clamp(3.0f, 0.0f, 2.0f) == 2 && Square(3.0) == 9);
    c.Near(DegreesToRadians(90.0), 1.5707963267948966, "degrees double", 1e-15, 0);
    c.Near(RadiansToDegrees(Pi<float>), 180.0, "radians float");
    c.That(Abs(-0.0) == 0 && !std::signbit(Abs(-0.0)) && Abs(-3.0) == 3, "abs and signed zero");
    c.That(Sign(-2.0) == -1 && Sign(0.0) == 0 && Sign(2.0) == 1 && Sign(nan) == 0, "sign");
    c.That(Min(-1.0, 5.0) == -1 && Max(-1.0, 5.0) == 5, "min/max");
    c.That(!IsFinite(nan) && !IsFinite(inf) && IsFinite(-0.0f), "finite classification");
    c.That(Clamp(2.0, 4.0, 1.0) == 2 && Saturate(-2.0) == 0 && Saturate(3.0) == 1,
           "interval policy");
    c.That(std::isnan(Saturate(nan)), "NaN stays NaN when saturated");
    c.That(Lerp(-1e308, 1e308, 0.5) == 0 && Lerp(1.0, 3.0, 0.0) == 1 &&
           Lerp(1.0, 3.0, 1.0) == 3 && Lerp(1.0, 3.0, 2.0) == 5, "stable lerp and extrapolation");
    c.Near(c.Value(InverseLerp(-1e308, 1e308, 0.0), "wide inverse lerp"), 0.5, "wide ratio");
    c.Near(c.Value(InverseLerp(10.0, 8.0, 7.0), "descending interval"), 1.5, "descending ratio");
    c.Near(c.Value(Remap(4.0, 2.0, 6.0, -10.0, 0.0), "remap"), -5, "remap value");
    c.That(!Remap(1.0, 0.0, 0.0, 1.0, 2.0) && !InverseLerp(0.0f, 2.0f, inf) &&
           !Remap(2.0, 0.0, 1.0, 0.0, 1e308), "invalid interpolation");
    c.That(SmoothStep(0.0) == 0 && SmoothStep(1.0) == 1 && SmoothStep(0.5) == 0.5 &&
           SmootherStep(0.0f) == 0 && SmootherStep(1.0f) == 1 && SmootherStep(0.5f) == 0.5f,
           "smooth interpolation");
    c.That(NearlyEqual(0.001, 0.002, 0.00101, 0.0) && !NearlyEqual(0.001, 0.002, 0.0009, 0.0) &&
           NearlyEqual(100001.0, 100000.0, 0.0, 0.000011) &&
           !NearlyEqual(100001.0, 100000.0, 0.0, 0.000009) &&
           !NearlyEqual(nan, nan) && !NearlyEqual(inf, inf) && !NearlyEqual(1.0, 1.0, -1.0, 0.0) &&
           NearlyEqual(-1e308, 1e308, 0.0, 2.0), "absolute, relative, and invalid tolerances");
    c.That(WrapRadians(Pi<float>) == -Pi<float>, "positive boundary wraps to negative");
    c.Near(WrapRadians(-5 * Pi<double> / 2), -HalfPi<double>, "negative wrap");
    c.Near(WrapRadians(9 * Pi<double> / 4), Pi<double> / 4, "positive wrap");
    c.That(std::isnan(WrapRadians(inf)), "infinite wrap");
    c.That(MoveTowards(3.0f, 1.0f, 0.5f) == 2.5f && MoveTowards(1.0, 3.0, 4.0) == 3.0 &&
           MoveTowards(4.0, 2.0, 0.0) == 4.0 && !MoveTowards(1.0, 0.0, -1.0), "move towards");
}

void Vectors(Check& c) {
    constexpr Vec2 a2{3, 4}, b2{1, -2};
    static_assert(a2 + b2 == Vec2{4, 2} && Cross(a2, b2) == -10 && Perpendicular(a2) == Vec2{-4, 3});
    static_assert(Cross(Forward, Left) == Up && Dot(Vec4{1, 2, 3, 4}, Vec4{2, 1, 0, -1}) == 0);
    c.Near(Length(a2), 5, "Vec2 length");
    c.Near(Distance(Vec3{1, 0, 0}, Vec3{1, 2, 0}), 2, "distance");
    c.That(ComponentMultiply(Vec3{3, 5, 8}, Vec3{2, 0, -1}) == Vec3{6, 0, -8} &&
           ComponentDivide(Vec3{4, 6, 8}, Vec3{2, 3, 2}) == Vec3{2, 2, 4}, "componentwise");
    c.That(Clamp(Vec3{-2, 1, 5}, Vec3{}, Vec3{1, 2, 3}) == Vec3{0, 1, 3} &&
           Lerp(Vec3{}, Vec3{2, 4, 6}, 0.5f) == Vec3{1, 2, 3}, "vector clamp and lerp");
    c.Near(c.Value(TryProject(Vec3{3, 4, 5}, Vec3{0, 2, 0}), "project"), Vec3{0, 4, 0}, "projection");
    c.Near(c.Value(TryReject(Vec3{3, 4, 5}, Left), "reject"), Vec3{3, 0, 5}, "rejection");
    c.Near(c.Value(TryReflect(Vec3{2, -4, 1}, Left), "reflect"), Vec3{2, 4, 1}, "reflection");
    c.Near(c.Value(TryAngleBetween(Forward, -Forward), "angle"), Pi<float>, "opposed angle");
    c.That(!TryNormalize(Vec3{}) && !TryNormalize(Vec4{0, nan, 0, 0}) &&
           !TryReflect(Up, Vec3{}) && !TryAngleBetween(Up, Vec3{}) &&
           NormalizedOr(Vec3{}, Up) == Up && !TryToFloat(DVec3{1e80, 0, 0}), "invalid vectors");
    c.Near(c.Value(TryNormalize(Vec3{1e-40f, 0, 0}), "tiny norm"), Forward, "tiny vector");
    c.Near(c.Value(TryNormalize(DVec3{1e300, 1e300, 0}), "huge norm"),
           DVec3{0.7071067811865475, 0.7071067811865475, 0}, "huge double norm", 1e-14, 0);
    c.Near(c.Value(TryNormalize(DVec3{1e-310, 0, 0}), "tiny double norm").x, 1, "tiny double");
    const auto largest = std::numeric_limits<float>::max();
    c.That(IsFinite(Length(Vec3{largest, 0, 0})) && !IsFinite(Length(Vec3{largest, largest, 0})),
           "representable length vs raw overflow");
    c.That(!TryOrthonormalBasis(Forward, Vec3{1, 0, 1e-8f}), "nearly parallel basis refused");
    const auto basis = c.Value(TryOrthonormalBasis(Forward, Vec3{0, 1, 1}), "basis");
    c.Near(Cross(basis.forward, basis.left), basis.up, "positive handedness");
    try {
        (void)a2[2];
        c.Fail("index should throw");
    } catch (const std::out_of_range&) {}

    const auto lone = std::make_unique<Vec3>(Vec3{3,4,12});
    c.Near(Length(*lone), 13, "isolated 12-byte vector");

    Random r(seed, 1);
    double worstCross = 0, worstUnit = 0, worstDot = 0;
    for (std::size_t i = 0; i < cases; ++i) {
        const auto a = UniformVec(r, -4, 4), b = UniformVec(r, -4, 4);
        c.Case(i, a.x, a.y, a.z, b.x, b.y, b.z);
        const double x = a.x, y = a.y, z = a.z;
        worstDot = std::max(worstDot, c.Near(Dot(a, b), x*b.x + y*b.y + z*b.z, "dot wide reference"));
        worstCross = std::max(worstCross, c.Near(Cross(a, b),
            DVec3{y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}, "cross wide reference"));
        const auto unit = c.Value(TryNormalize(a), "normalize");
        const double length = std::sqrt(x*x+y*y+z*z);
        c.Near(unit, DVec3{x/length, y/length, z/length}, "normal reference");
        worstUnit = std::max(worstUnit, c.Near(std::hypot(unit.x, unit.y, unit.z), 1, "unit norm"));
    }
    Check::Metric("vector", cases, "dot_max_abs", worstDot);
    Check::Metric("vector", cases, "cross_max_abs", worstCross);
    Check::Metric("vector", cases, "unit_norm_max_abs", worstUnit);
}
}
