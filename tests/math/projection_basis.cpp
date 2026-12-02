#include "test.hpp"

namespace stratum::math::test {
namespace {
Mat4 Perspective(Check& c, float aspect = 1.0f) {
    return c.Value(TryPerspectiveRH_NO(HalfPi<float>,aspect,10,1000), "perspective");
}
Mat4 BaseView(Check& c) {
    return c.Value(TryLookAtRH({}, Forward, Up), "base camera");
}
}

void Projection(Check& c) {
    for (const auto aspect : {0.5f, 1.0f, 16.0f/9, 3.0f}) {
        const auto p = Perspective(c,aspect);
        c.Near(p(0,0), 1.0/aspect, "vertical FOV and aspect");
        c.Near(p(1,1), 1, "vertical scale");
        c.Near(p(2,2), -101.0/99, "depth coefficient");
        c.Near(p(2,3), -2000.0/99, "depth offset");
        c.Near(p(3,2), -1, "homogeneous w");
        c.Near(c.Value(TryProjectPoint(p,{0,0,-10}), "near"), Vec3{0,0,-1}, "near maps -1");
        c.Near(c.Value(TryProjectPoint(p,{0,0,-1000}), "far"), Vec3{0,0,1}, "far maps +1");
        c.Near(c.Value(TryProjectPoint(p,{10*aspect,10,-10}),"upper-right"),
               Vec3{1,1,-1}, "perspective corner");
    }
    const auto ortho = c.Value(TryOrthographicRH_NO(-11,29,-20,10,10,1000), "ortho");
    c.Near(c.Value(TryProjectPoint(ortho,{-11,-20,-10}), "ortho lower"), Vec3{-1,-1,-1}, "ortho lower");
    c.Near(c.Value(TryProjectPoint(ortho,{29,10,-1000}), "ortho upper"), Vec3{1,1,1}, "ortho upper");
    c.Near(c.Value(TryProjectPoint(ortho,{9,-5,-505}), "ortho center"), Vec3{}, "ortho center");
    c.That(!TryPerspectiveRH_NO(0,1,1,2) && !TryPerspectiveRH_NO(Pi<float>,1,1,2) &&
           !TryPerspectiveRH_NO(1,0,1,2) && !TryPerspectiveRH_NO(1,inf,1,2) &&
           !TryPerspectiveRH_NO(1,1,0,2) && !TryPerspectiveRH_NO(1,1,2,1) &&
           !TryPerspectiveRH_NO(1,1,1,1e30f) && !TryOrthographicRH_NO(0,0,0,1,1,2) &&
           !TryOrthographicRH_NO(0,1,1,0,1,2) && !TryOrthographicRH_NO(0,1,0,1,0,2), "invalid projection");
}

void Camera(Check& c) {
    const auto view = BaseView(c);
    const auto p = Perspective(c);
    const auto vp = p*view;
    c.That(LinearPart(view) == YUpBasis, "baseline view");
    c.That(TransformDirection(view,Forward) == Vec3{0,0,-1} &&
           TransformDirection(view,Up) == Vec3{0,1,0} &&
           TransformDirection(view,Right) == Vec3{1,0,0}, "basis mapping");
    const auto translated = c.Value(TryLookAtRH({11,22,33},{11,23,33},Up), "translated view");
    c.Near(TransformPointAffine(translated, {11,22,33}), Vec3{}, "eye world -> view origin");
    c.Near(TransformPointAffine(translated, {11,32,33}), Vec3{0,0,-10}, "rotated target");
    c.That(!TryLookAtRH({}, {}, Up) && !TryLookAtRH({}, Forward, Forward) &&
           !TryLookAtRH({nan,0,0},Forward,Up), "bad eye and up");
    constexpr Viewport v{100,200,800,600};
    auto center = c.Value(TryProject({10,0,0},vp,v), "center near");
    c.That(center.insideClip, "near inside");
    c.Near(center.pixelDepth, Vec3{500,500,0}, "offset viewport center");
    const auto corner = c.Value(TryProject({10,-10,10},vp,v), "upper right near");
    c.That(corner.insideClip, "near corner inclusive");
    c.Near(corner.pixelDepth, Vec3{900,200,0}, "top-left pixel convention");
    const auto outside = c.Value(TryProject({50,100,0},vp,v), "outside still projected");
    c.That(!outside.insideClip, "outside not visible");
    c.That(!TryProject({-10,0,0},vp,v) && !TryProject({},vp,v) &&
           !TryProject({1e-20f,1,0},vp,v) && !TryProject({10,0,0},vp,Viewport{0,0,0,1}) &&
           !TryUnproject({500,500,0},Mat4{},v) && !TryUnproject({500,500,-0.1f},vp,v) &&
           !TryScreenRay({nan,0},vp,v), "bad projection or inverse");
    c.Near(c.Value(TryProjectPoint(Mat4::Identity()*1e-20f,{2,3,4}), "scaled homogeneity"),
           Vec3{2,3,4}, "w check relative");
    const auto ray = c.Value(TryScreenRay({500,500},vp,v), "central ray");
    c.Near(ray.origin, Vec3{10,0,0}, "near origin");
    c.Near(ray.direction, Forward, "central direction");
    const auto ortho = c.Value(TryOrthographicRH_NO(-20,20,-10,10,10,1000),"ortho") * view;
    const auto orthoRay = c.Value(TryScreenRay({100,200},ortho,v), "corner ray orthographic");
    c.Near(orthoRay.origin, Vec3{10,20,10}, "ortho near offset");
    c.Near(orthoRay.direction, Forward, "ortho rays parallel");

    Random r(seed, 6);
    double maxAbsolute = 0, maxRelative = 0, maxDepth = 0;
    for (std::size_t i=0; i<cases; ++i) {
        const auto aspect = Uniform(r,0.5f,3), depth = Uniform(r,20,500);
        const auto sx = Uniform(r,-0.95f,0.95f), sy = Uniform(r,-0.95f,0.95f);
        const auto eye = UniformVec(r,-100,100);
        const Viewport viewport{Uniform(r,-500,500),Uniform(r,-500,500),Uniform(r,320,1920),Uniform(r,240,1080)};
        const auto look = c.Value(TryLookAtRH(eye,eye+Forward,Up), "seeded camera");
        const auto matrix = Perspective(c,aspect)*look;
        const Vec3 world{eye.x+depth,eye.y-depth*sx*aspect,eye.z+depth*sy};
        c.Case(i,world.x,world.y,world.z,eye.x,eye.y,eye.z,aspect,viewport.left,viewport.top,viewport.width,viewport.height);
        const auto pixel = c.Value(TryProject(world,matrix,viewport), "project sample");
        c.That(pixel.insideClip, "sample lies in clip volume");
        const double d = static_cast<double>(world.x)-eye.x;
        const double expectedDepth = (1000.0 - 10000.0/d)/990.0;
        maxDepth = std::max(maxDepth,c.Near(pixel.pixelDepth.z,expectedDepth,"analytic depth",2e-6,0));
        c.Near(pixel.pixelDepth.x,viewport.left+(1.0+sx)*viewport.width/2,"analytic X",0.002,0);
        c.Near(pixel.pixelDepth.y,viewport.top+(1.0-sy)*viewport.height/2,"analytic Y",0.002,0);
        const auto restored = c.Value(TryUnproject(pixel.pixelDepth,matrix,viewport), "round-trip sample");
        const auto displacement = ToDouble(world)-ToDouble(restored);
        const double absolute = std::hypot(displacement.x,displacement.y,displacement.z);
        const double relative = absolute / std::hypot(static_cast<double>(world.x)-eye.x,
                                                       static_cast<double>(world.y)-eye.y,
                                                       static_cast<double>(world.z)-eye.z);
        maxAbsolute = std::max(maxAbsolute,c.Near(absolute,0,"world round-trip cm",std::max(0.02,1e-4*d),0));
        maxRelative = std::max(maxRelative,relative);
    }
    Check::Metric("camera", cases, "round_trip_max_cm", maxAbsolute);
    Check::Metric("camera", cases, "round_trip_max_relative", maxRelative);
    Check::Metric("camera", cases, "analytic_depth_max_abs", maxDepth);
}

void Frusta(Check& c) {
    const auto vp = Perspective(c)*BaseView(c);
    const auto f = c.Value(TryExtractFrustum(vp), "extract frustum");
    constexpr Vec3 center{50,0,0};
    const std::array<Vec3,6> outside{{{50,60,0},{50,-60,0},{50,0,-60},{50,0,60},{5,0,0},{1100,0,0}}};
    for (std::size_t i=0; i<6; ++i) {
        c.Case(i,outside[i].x,outside[i].y,outside[i].z);
        const auto& plane = f.Planes()[i];
        c.Near(Length(plane.normal),1,"normalized plane");
        c.That(TrySignedDistance(plane,center) > 0 && TrySignedDistance(plane,outside[i]) < 0 &&
               TryClassify(f,outside[i]) == Classification::outside, "inward plane");
    }
    c.That(TryClassify(f,center) == Classification::inside &&
           TryClassify(f,Vec3{10,0,0}) == Classification::intersect &&
           TryClassify(f,Vec3{1000,0,0}) == Classification::intersect &&
           TryClassify(f,Vec3{50,50,0}) == Classification::intersect, "point boundary");
    c.That(TryClassify(f,Sphere{{15,0,0},5}) == Classification::intersect &&
           TryClassify(f,Sphere{{4,0,0},5}) == Classification::outside &&
           TryClassify(f,Sphere{center,5}) == Classification::inside, "sphere classes");
    c.That(TryClassify(f,Aabb{{0,-1,-1},{10,1,1}}) == Classification::intersect &&
           TryClassify(f,Aabb{{0,-1,-1},{9,1,1}}) == Classification::outside &&
           TryClassify(f,Aabb{{30,-1,-1},{50,1,1}}) == Classification::inside, "AABB classes");
    const auto moved = c.Value(TryExtractFrustum(Perspective(c)*c.Value(
        TryLookAtRH({100,20,30},{100,21,30},Up),"turned view")), "turned frustum");
    c.That(TryClassify(moved,Vec3{100,40,30}) == Classification::inside &&
           TryClassify(moved,Vec3{110,19,30}) == Classification::outside, "translated and turned");
    c.That(!TryExtractFrustum(Mat4{}) && !TryExtractFrustum(vp * -1) && !TryClassify(f,Vec3{nan,0,0}) &&
           !TryClassify(f,Sphere{{},-1}) && !TryClassify(f,Aabb{{1,1,1},{}}), "invalid frustum or objects");
}

void Basis(Check& c) {
    c.That(YUpBasis*Transpose(YUpBasis) == Mat3::Identity() && Determinant(YUpBasis) == 1, "orthogonal proper basis");
    c.Near(CmToMeters(42.5),0.425,"cm to m");
    c.Near(MetersToCm(1.0f),100,"m to cm");
    c.Near(ToYUpMeters(Vec3{100,200,300}),Vec3{-2,3,-1},"position basis");
    c.Near(FromYUpMeters(DVec3{-2,3,-1}),DVec3{100,200,300},"position inverse");
    c.Near(ToYUpMetersPerSecond(Vec3{150,20,-40}),Vec3{-0.2f,-0.4f,-1.5f},"velocity basis");
    c.Near(FromYUpMetersPerSecond(ToYUpMetersPerSecond(Vec3{150,20,-40})),Vec3{150,20,-40},"velocity inverse");
    c.Near(ToYUpMetersPerSecondSquared(Vec3{0,0,-981}),Vec3{0,-9.81f,0},"gravity");
    c.Near(FromYUpMetersPerSecondSquared(Vec3{0,-9.81f,0}),Vec3{0,0,-981},"gravity inverse");
    c.That(FromYUpDirection(ToYUpDirection(Forward)) == Forward &&
           Cross(ToYUpDirection(Forward),ToYUpDirection(Left)) == ToYUpDirection(Up), "cross invariance");
    const auto q = c.Value(TryFromEuler({0.3f,0.4f,0.8f}),"mixed source rotation");
    const auto adapted = c.Value(TryToYUpRotation(q),"convert rotation");
    const auto back = c.Value(TryFromYUpRotation(adapted),"convert back");
    const Vec3 vector{0.5f,0.3f,1.2f};
    c.Near(RotateUnit(adapted,ToYUpDirection(vector)),ToYUpDirection(RotateUnit(q,vector)),"conjugation");
    c.Near(RotateUnit(q,vector),RotateUnit(back,vector),"rotation round-trip");
    const Aabb cm{{0,100,-300},{100,250,-50}};
    const auto meters = c.Value(TryToYUpMeters(cm),"bounds");
    c.Near(meters.min,Vec3{-2.5f,-3,-1},"signed bounds min");
    c.Near(meters.max,Vec3{-1,-0.5f,0},"signed bounds max");
    const auto restored = c.Value(TryFromYUpMeters(meters),"bounds inverse");
    c.Near(restored.min,cm.min,"bounds inverse min");
    c.Near(restored.max,cm.max,"bounds inverse max");
}
}
