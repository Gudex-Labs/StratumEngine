#include "test.hpp"

namespace stratum::math::test {
namespace {
double Orientation(Check& c, Quaternion a, Quaternion b, std::string_view label) {
    const double dot = static_cast<double>(a.x)*b.x + static_cast<double>(a.y)*b.y +
                       static_cast<double>(a.z)*b.z + static_cast<double>(a.w)*b.w;
    return c.Near(std::abs(dot), 1, label, 2e-5, 0);
}
}

void Quaternions(Check& c) {
    const auto yaw = c.Value(TryAxisAngle(Vec3{0,0,10}, HalfPi<float>), "axis angle");
    const auto pitch = c.Value(TryAxisAngle(Left, HalfPi<float>), "pitch");
    c.Near(c.Value(TryRotate(yaw, Forward), "rotate"), Left, "positive yaw");
    c.Near(c.Value(TryRotate(-yaw, Forward), "rotate negative quaternion"), Left, "orientation sign");
    c.Near(c.Value(TryRotate(yaw*pitch, Forward), "compose"), -Up, "Hamilton applies right first");
    c.Near(c.Value(TryRotate(pitch*yaw, Forward), "reverse compose"), Left, "noncommutative");
    const Quaternion q{0,0,2,2};
    c.Near(c.Value(TryRotate(q, Forward), "non-unit normalized"), Left, "non-unit input");
    const auto qi = c.Value(TryInverse(q), "quaternion inverse");
    c.Near(Components(q * qi), Vec4{0,0,0,1}, "inverse cancels magnitude");
    c.Near(Components(Conjugate(q)), Vec4{0,0,-2,2}, "conjugate");
    const Quaternion zero{0,0,0,0};
    c.That(!TryNormalize(zero) && !TryInverse(zero) && !TryToMatrix(zero) &&
           !TryRotate(zero, Forward) && !TryRotate(q, Vec3{inf,0,0}) &&
           !TryAxisAngle({}, 1) && !TryAxisAngle(Up, inf) &&
           !TryFromMatrix(Mat3::Zero()) &&
           !TryFromMatrix(LinearPart(Scale({-1,1,1}))) &&
           !TryFromMatrix(Mat3({1,0,0,0.2f,1,0,0,0,1})), "invalid quaternion and matrix");
    const auto looked = c.Value(TryLookRotation(Left, Up), "look rotation");
    c.Near(RotateUnit(looked, Forward), Left, "look uses +X");
    c.Near(RotateUnit(looked, Up), Up, "look up");
    c.That(!TryLookRotation(Forward, Forward) && !TryLookRotation({}, Up), "invalid look basis");

    Random r(seed, 4);
    double angleError = 0, unitError = 0, matrixError = 0;
    for (std::size_t i=0; i<cases; ++i) {
        const Vec3 axis{Uniform(r, 0.2f, 2), Uniform(r), Uniform(r)};
        const auto v = UniformVec(r, -5, 5);
        const auto radians = Uniform(r, -Pi<float>, Pi<float>);
        c.Case(i,axis.x,axis.y,axis.z,v.x,v.y,v.z,radians);
        const auto rotation = c.Value(TryAxisAngle(axis, radians), "sample rotation");
        const double norm = std::hypot(std::hypot(rotation.x, rotation.y), std::hypot(rotation.z, rotation.w));
        unitError = std::max(unitError, c.Near(norm, 1, "unit quaternion", 2e-5, 0));
        const DVec3 p = ToDouble(v);
        const auto k = ToDouble(axis) / std::hypot(static_cast<double>(axis.x), axis.y, axis.z);
        const double cs = std::cos(static_cast<double>(radians)), sn = std::sin(static_cast<double>(radians));
        const auto expected = cs*p + sn*Cross(k,p) + (1-cs)*Dot(k,p)*k;
        angleError = std::max(angleError, c.Near(RotateUnit(rotation, v), expected, "Rodrigues"));
        const auto m = c.Value(TryToMatrix(rotation), "unit matrix");
        const auto recovered = c.Value(TryFromMatrix(m), "recover unit quaternion");
        matrixError = std::max(matrixError, Orientation(c, rotation, recovered, "matrix orientation"));
    }
    Check::Metric("quaternion", cases, "unit_max_abs", unitError);
    Check::Metric("quaternion", cases, "rodrigues_max_abs", angleError);
    Check::Metric("quaternion", cases, "matrix_abs_dot_max_error", matrixError);
}

void Euler(Check& c) {
    for (float sign : {-1.0f, 1.0f}) {
        const float rightAngle = sign * HalfPi<float>;
        c.Near(RotateUnit(c.Value(TryFromEuler({rightAngle,0,0}), "roll"), Left), sign*Up, "roll axis");
        c.Near(RotateUnit(c.Value(TryFromEuler({0,rightAngle,0}), "pitch"), Forward), -sign*Up, "pitch axis");
        c.Near(RotateUnit(c.Value(TryFromEuler({0,0,rightAngle}), "yaw"), Forward), sign*Left, "yaw axis");
        for (float delta : {0.0f, 1e-6f, 1e-4f}) {
            const auto rotation = c.Value(TryFromEuler({0.4f, rightAngle-sign*delta, -0.7f}), "gimbal lock");
            const auto euler = c.Value(TryToEuler(rotation), "canonical angles");
            if (delta <= 1e-6f) c.That(euler.roll == 0, "canonical roll zero");
            const auto back = c.Value(TryFromEuler(euler), "canonical rotation");
            c.Near(RotateUnit(back, Forward), RotateUnit(rotation, Forward), "near lock forward", 1e-5, 1e-5);
            c.Near(RotateUnit(back, Left), RotateUnit(rotation, Left), "near lock left", 1e-5, 1e-5);
        }
    }
    c.That(!TryFromEuler({0,nan,0}) && !TryToEuler(Quaternion{0,0,0,0}), "invalid Euler");
    Random r(seed, 5);
    double worst = 0;
    for (std::size_t i=0; i<cases; ++i) {
        const Vec3 a = UniformVec(r, -3, 3), v = UniformVec(r);
        c.Case(i,a.x,a.y,a.z,v.x,v.y,v.z);
        const auto q = c.Value(TryFromEuler({a.x,a.y,a.z}), "mixed rotation");
        const Vec3 expected = RotationZ(a.z) * (RotationY(a.y) * (RotationX(a.x)*v));
        worst = std::max(worst, c.Near(RotateUnit(q,v), expected, "Euler analytic axis sequence"));
        const auto canonical = c.Value(TryToEuler(q), "recover orientation");
        Orientation(c, q, c.Value(TryFromEuler(canonical), "construct canonical"), "Euler equivalent");
    }
    Check::Metric("euler", cases, "rotation_max_abs", worst);
}

void Interpolation(Check& c) {
    const Quaternion a;
    const auto b = c.Value(TryAxisAngle(Up, 2 * Pi<float>/3), "end rotation");
    for (const auto interpolate : {TryNlerp, TrySlerp}) {
        Orientation(c, c.Value(interpolate(a,b,0), "start"), a, "start orientation");
        Orientation(c, c.Value(interpolate(a,b,1), "end"), b, "end orientation");
        Orientation(c, c.Value(interpolate(b,-b,0.25f), "antipodal"), b, "same orientation antipodal");
        Orientation(c, c.Value(interpolate(b,b,0.6f), "identical"), b, "same orientation");
        const auto result = c.Value(interpolate(a,-b,0.5f), "shortest path");
        c.Near(RotateUnit(result, Forward), Vec3{0.5f,0.8660254038f,0}, "half short arc");
        c.Near(Length(result), 1, "normalized result", 2e-5, 0);
        c.That(!interpolate(a,b,-0.1f) && !interpolate(a,b,nan) &&
               !interpolate(a,Quaternion{0,0,0,0},0.5f), "invalid t and q");
    }
    const auto almost = c.Value(TryAxisAngle(Up, 0.0001f), "near endpoint");
    const auto mid = c.Value(TrySlerp(a,almost,0.5f), "near path");
    c.Near(RotateUnit(mid,Forward), DVec3{std::cos(0.00005),std::sin(0.00005),0}, "stable fallback", 1e-8, 1e-5);
    const auto atQuarter = c.Value(TrySlerp(a,b,0.25f), "quadrant");
    c.Near(RotateUnit(atQuarter,Forward), Vec3{0.8660254038f,0.5f,0}, "constant speed slerp");
}
}
