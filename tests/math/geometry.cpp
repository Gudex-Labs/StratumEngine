#include "test.hpp"

namespace stratum::math::test {
namespace {
void Hit(Check& c, const HitResult& h, double t, Vec3 point, std::string_view label) {
    c.That(h.status == QueryStatus::hit, label);
    c.Near(h.t, t, label);
    c.Near(h.point, point, label);
}
constexpr Aabb unit{{-1,-1,-1},{1,1,1}};
constexpr Triangle tri{{0,0,0},{4,0,0},{0,4,0}};
}

void RayFaces(Check& c) {
    const auto plane = c.Value(TryPlane(Vec3{0,0,2}, -4), "unit plane");
    const auto ray = c.Value(TryRay(Vec3{1,1,5}, Vec3{0,0,-8}), "normalize direction");
    Hit(c, Intersect(ray,plane), 3, {1,1,2}, "ray plane");
    c.That(Intersect(ray,plane).normal == Up, "plane normal consistent");
    Hit(c, Intersect(Ray{{1,1,2}, Up},plane), 0, {1,1,2}, "plane starts on boundary");
    c.That(Intersect(Ray{{0,0,2},Forward},plane).status == QueryStatus::coplanar &&
           Intersect(Ray{{0,0,3},Forward},plane).status == QueryStatus::miss &&
           Intersect(Ray{{0,0,3},Up},plane).status == QueryStatus::miss, "plane coplanar/parallel/behind");
    c.That(!TryRay({}, Vec3{}) && !TryRay(Vec3{nan,0,0}, Forward) && !TryPlane(Vec3{}, 0) &&
           Intersect(Ray{{},Vec3{2,0,0}},plane).status == QueryStatus::invalid, "invalid plane or ray");

    const auto hit = Intersect(ray,tri,FaceCull::back);
    Hit(c, hit, 5, {1,1,0}, "front triangle");
    const auto bary = c.Value(hit.barycentric, "hit barycentrics");
    c.Near(bary, Vec3{0.5f,0.25f,0.25f}, "triangle ABC weights");
    c.Near(bary.x+bary.y+bary.z, 1, "weight sum");
    c.Near(bary.x*tri.a+bary.y*tri.b+bary.z*tri.c, hit.point, "weights reconstruct");
    const Ray back{{1,1,-5},Up};
    Hit(c, Intersect(back,tri,FaceCull::front), 5, {1,1,0}, "back triangle");
    c.That(Intersect(back,tri).normal == Up &&
           Intersect(back,tri,FaceCull::back).status == QueryStatus::miss &&
           Intersect(ray,tri,FaceCull::front).status == QueryStatus::miss, "culling and winding");
    Hit(c, Intersect(Ray{{2,2,0},Up},tri), 0, {2,2,0}, "edge and t=0");
    c.That(Intersect(Ray{{5,1,5},-Up},tri).status == QueryStatus::miss &&
           Intersect(Ray{{},Forward},tri).status == QueryStatus::coplanar &&
           Intersect(Ray{{0,0,1},Forward},tri).status == QueryStatus::miss &&
           Intersect(ray,Triangle{}).status == QueryStatus::invalid, "triangle invalid and misses");

    for (const float scale : {1e-15f, 1e15f}) {
        const Triangle scaled{tri.a*scale,tri.b*scale,tri.c*scale};
        const Ray scaledRay{{scale,scale,scale},-Up};
        const auto scaledHit = Intersect(scaledRay, scaled);
        c.That(scaledHit.status == QueryStatus::hit, "same triangle at extreme scales");
        c.Near(scaledHit.t / scale, 1, "scale invariant hit parameter");
        c.Near(c.Value(scaledHit.barycentric, "scale invariant weights"), bary, "scaled triangle barycentrics");
        c.That(!IsValid(Triangle{{},{scale,0,0},{2*scale,1e-9f*scale,0}}), "relative skinny-triangle cutoff");
    }
}

void RayBounds(Check& c) {
    Hit(c, Intersect(Ray{{-3,0,0},Forward}, unit), 2, {-1,0,0}, "ray box entry");
    const auto exit = Intersect(Ray{{},Forward},unit);
    Hit(c, exit, 1, {1,0,0}, "ray box exit");
    c.That(exit.startedInside && exit.normal == Forward, "inside exit normal");
    Hit(c, Intersect(Ray{{0,1,0},Forward},unit), 0, {0,1,0}, "ray on slab boundary");
    c.That(Intersect(Ray{{-3,2,0},Forward},unit).status == QueryStatus::miss &&
           Intersect(Ray{{3,0,0},Forward},unit).status == QueryStatus::miss &&
           Intersect(Ray{},Aabb{}).status == QueryStatus::miss, "parallel, negative t, empty");
    Hit(c, Intersect(Ray{{-3,0,0},Forward},Aabb{{},{}}), 3, {}, "point bounds");

    constexpr Sphere s{{},1};
    Hit(c, Intersect(Ray{{-3,1,0},Forward},s), 3, {0,1,0}, "sphere tangent");
    const auto sphereExit = Intersect(Ray{{},Up},s);
    Hit(c, sphereExit, 1, Up, "sphere inside exit");
    c.That(sphereExit.startedInside && sphereExit.normal == Up, "sphere normal");
    Hit(c, Intersect(Ray{Forward,Forward},s), 0, Forward, "sphere starts on boundary");
    c.That(Intersect(Ray{{3,0,0},Forward},s).status == QueryStatus::miss &&
           Intersect(Ray{},Sphere{{},-1}).status == QueryStatus::invalid, "sphere invalid and behind");
    const auto pointSphere = Intersect(Ray{{-2,0,0},Forward},Sphere{});
    Hit(c, pointSphere, 2, {}, "point sphere");
    c.That(!pointSphere.normal, "point sphere has no normal");
    for (const float scale : {1e-15f, 1e15f}) {
        const auto tangent = Intersect(Ray{{-2*scale, scale,0},Forward}, Sphere{{},scale});
        c.That(tangent.status == QueryStatus::hit, "tangent with relative precision");
        c.Near(tangent.t / scale, 2, "scaled sphere tangent");
        const float outside = std::nextafter(scale, inf);
        c.That(Intersect(Ray{{-2*scale,outside,0},Forward},Sphere{{},scale}).status == QueryStatus::miss,
               "one ULP outside scaled sphere");
    }
    const Obb obb{{10,20,30},{1,2,3},{Left,-Forward,Up}};
    const auto obbHit = Intersect(Ray{{15,20,30},-Forward},obb);
    Hit(c, obbHit, 3, {12,20,30}, "rotated box world hit");
    c.That(obbHit.normal == Forward, "world normal from local slab");
    c.That(Intersect(Ray{}, Obb{{},{1,1,1},{Forward,Forward,Up}}).status == QueryStatus::invalid, "bad OBB");

    Hit(c, Intersect(Segment{{-3,0,0},{3,0,0}},unit), 1.0/3, {-1,0,0}, "segment box t fraction");
    c.That(Intersect(Segment{{-3,0,0},{-2,0,0}},unit).status == QueryStatus::miss,
           "segment limit");
    const auto inner = Intersect(Segment{{},{0.25f,0,0}},unit);
    Hit(c, inner, 0, {}, "contained segment");
    c.That(!inner.normal && inner.startedInside, "no boundary contained");
    Hit(c, Intersect(Segment{{0,0,-2},{0,0,2}},Plane{}), 0.5, {}, "segment plane t fraction");
    c.That(Intersect(Segment{{0,0,-2},{0,0,-1}},Plane{}).status == QueryStatus::miss &&
           Intersect(Segment{{},{1,0,0}},Plane{}).status == QueryStatus::coplanar &&
           Intersect(Segment{},Plane{}).status == QueryStatus::coplanar, "finite and coplanar segments");
}

void Bounds(Check& c) {
    const auto expanded = c.Value(TryExpand(Aabb{},Vec3{-2,5,6}), "expand empty");
    c.That(expanded.min == expanded.max && expanded.max == Vec3{-2,5,6}, "explicit empty");
    const auto united = c.Value(TryUnion(expanded,unit), "union");
    c.That(united.min == Vec3{-2,-1,-1} && united.max == Vec3{1,5,6}, "union result");
    c.That(TryContains(united,unit) == true && TryContains(unit,united) == false &&
           TryContains(unit,Aabb{}) == true && TryContains(Aabb{},Forward) == false, "containment");
    c.That(TryOverlap(unit,Aabb{{1,-1,0},{2,2,1}}) == true && TryOverlap(unit,Aabb{}) == false,
           "inclusive overlap");
    c.That(!TryUnion(Aabb{{1,1,1},{}},unit), "invalid bounds");
    c.Near(c.Value(TryCenter(united),"center"), Vec3{-0.5f,2,2.5f}, "center");
    c.Near(c.Value(TryExtents(unit),"extents"), Vec3{1,1,1}, "half extents");
    c.Near(c.Value(TrySurfaceArea(unit),"area"), 24, "surface area");
    c.Near(c.Value(TryClosestPoint(unit, Vec3{3,0,-3}),"closest box"), Vec3{1,0,-1}, "box clamp");

    auto sheared = FromLinear(Mat3({-2,1,-1,0,3,0,0.5f,0,2}),Vec3{4,1,-5});
    const auto transformed = c.Value(TryTransformBounds(sheared,united),"transformed box");
    DVec3 lo{inf,inf,inf}, hi{-inf,-inf,-inf};
    for (unsigned i=0; i<8; ++i) {
        const DVec3 v{i&1 ? united.max.x : united.min.x, i&2 ? united.max.y : united.min.y,
                      i&4 ? united.max.z : united.min.z};
        const DVec3 point{4-2*v.x+0.5*v.z, 1+v.x+3*v.y, -5-v.x+2*v.z};
        lo = Min(lo,point);
        hi = Max(hi,point);
    }
    c.Near(transformed.min,lo,"eight-corner lower");
    c.Near(transformed.max,hi,"eight-corner upper");
    c.That(!TryTransformBounds(Mat4{},unit) && TryTransformBounds(Mat4::Identity(),Aabb{})->empty, "bounds validation");

    c.That(TryContains(Sphere{{},1},Forward) == true && TryContains(Sphere{{},1},Vec3{2,0,0}) == false &&
           TryOverlap(Sphere{{},1},Sphere{{2,0,0},1}) == true &&
           TryOverlap(Sphere{{},1},Sphere{{2.001f,0,0},1}) == false &&
           TryOverlap(unit,Sphere{{2,0,0},1}) == true && TryOverlap(unit,Sphere{{2,2,0},1}) == false,
           "sphere and AABB contacts");
    const Obb origin{{},{1,1,1}};
    const Obb touching{{2,0,0},{1,1,1}};
    c.That(TryOverlap(origin,touching) == true && TryContains(touching,Forward) == true, "OBB touching");
    const auto almost = RotationZ(1e-6f);
    const Obb nearParallel{{1.9999f,0,0},{1,1,1},{almost.Column(0),almost.Column(1),almost.Column(2)}};
    auto separated = nearParallel;
    separated.center.x = 2.001f;
    c.That(TryOverlap(origin,nearParallel) == true && TryOverlap(origin,separated) == false &&
           TryOverlap(separated,origin) == false, "SAT nearly parallel");
    // All six face axes overlap. Only an edge cross-product separates the two thin boxes.
    const auto skew = RotationZ(-2.058636f)*RotationY(-0.6762563f)*RotationX(0.7471308f);
    const Obb thinA{{},{1.15f,0.26f,0.32f}};
    const Obb thinB{{-0.8135842f,-0.5886736f,-1.1445192f},{1.26f,0.33f,0.24f},
                    {skew.Column(0),skew.Column(1),skew.Column(2)}};
    for (const auto axis : {thinA.axes[0],thinA.axes[1],thinA.axes[2],thinB.axes[0],thinB.axes[1],thinB.axes[2]}) {
        double radius = 0;
        for (std::size_t i=0; i<3; ++i)
            radius += std::abs(Dot(axis,thinA.axes[i]))*thinA.halfExtents[i] +
                      std::abs(Dot(axis,thinB.axes[i]))*thinB.halfExtents[i];
        c.That(std::abs(Dot(axis,thinB.center)) < radius, "cross-only fixture overlaps on each face");
    }
    c.That(TryOverlap(thinA,thinB) == false, "edge SAT axis required");
}

void Geometry(Check& c) {
    const auto plane = c.Value(TryPlaneFromPoint(Vec3{0,0,5},Vec3{1,2,3}), "plane from point");
    c.Near(c.Value(TrySignedDistance(plane,Vec3{1,2,-2}), "signed dist"), -5, "plane sign");
    c.Near(c.Value(TryProjectPoint(plane,Vec3{2,4,8}), "plane projection"), Vec3{2,4,3}, "plane projection");
    c.Near(c.Value(TryArea(tri),"triangle area"), 8, "triangle area");
    c.Near(c.Value(TryNormal(tri),"triangle normal"),Up,"triangle normal");
    c.Near(c.Value(TryBarycentric(tri,{1,2,8}),"off-plane barycentric"),Vec3{0.25f,0.25f,0.5f},"projected weights");
    c.Near(c.Value(TryClosestPoint(tri,{1,2,8}),"inside projection"),Vec3{1,2,0},"closest interior");
    c.Near(c.Value(TryClosestPoint(tri,{4,4,3}),"edge projection"),Vec3{2,2,0},"closest hypotenuse");
    c.Near(c.Value(TryClosestPoint(tri,{-3,-2,1}),"vertex projection"),Vec3{},"closest vertex");
    c.Near(c.Value(TryClosestPoint(Segment{{1,2,3},{1,2,3}},{}),"zero segment"),Vec3{1,2,3},"zero segment point");
    c.Near(c.Value(TryClosestPoint(Segment{{},{1,0,0}},{2,3,4}),"clamped segment"),Forward,"closest endpoint");
    c.That(!TryArea(Triangle{}) && !TryNormal(Triangle{}) && !TryClosestPoint(Triangle{}, {}) &&
           !TryBarycentric(Triangle{}, {}) && !TrySignedDistance(Plane{Vec3{},0}, Forward), "invalid degenerate");
}
}
