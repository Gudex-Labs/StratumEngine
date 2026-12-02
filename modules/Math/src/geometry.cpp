#include <stratum/math/geometry.hpp>

#include "internal.hpp"

namespace stratum::math {
namespace {
constexpr double unitTolerance = 2e-5;
constexpr double parallelTolerance = 1e-12;
constexpr double triangleTolerance = 1e-7;
constexpr double baryTolerance = 1e-8;
constexpr double roundoff = 16 * std::numeric_limits<double>::epsilon();
constexpr double infinity = std::numeric_limits<double>::infinity();

bool IsUnit(Vec3 v) noexcept {
    return IsFinite(v) && Abs(LengthSquared(ToDouble(v)) - 1) <= unitTolerance;
}

bool Nonnegative(Vec3 v) noexcept { return v.x >= 0 && v.y >= 0 && v.z >= 0; }

bool InBounds(DVec3 p, DVec3 lo, DVec3 hi) noexcept {
    return lo.x <= p.x && p.x <= hi.x && lo.y <= p.y && p.y <= hi.y && lo.z <= p.z && p.z <= hi.z;
}

HitResult Status(QueryStatus status) noexcept {
    HitResult result;
    result.status = status;
    return result;
}

HitResult MakeHit(double t, DVec3 origin, DVec3 direction, std::optional<Vec3> normal,
                  bool inside = false, std::optional<Vec3> barycentric = std::nullopt) noexcept {
    const auto point = TryToFloat(origin + t * direction);
    if (!point || !IsFinite(t)) return Status(QueryStatus::invalid);
    return {QueryStatus::hit, t == 0 ? 0.0 : t, *point, normal, barycentric, inside};
}

struct TriangleFrame {
    DVec3 a, b, c, normal;
    double areaTwice;
};

std::optional<TriangleFrame> Frame(const Triangle& t) noexcept {
    if (!IsFinite(t.a) || !IsFinite(t.b) || !IsFinite(t.c)) return std::nullopt;
    const auto a = ToDouble(t.a), b = ToDouble(t.b), c = ToDouble(t.c);
    const auto ab = b - a, ac = c - a, bc = c - b;
    const auto n = Cross(ab, ac);
    const double areaTwice = Length(n);
    const double maxEdgeSquared = Max(LengthSquared(ab), Max(LengthSquared(ac), LengthSquared(bc)));
    if (areaTwice <= triangleTolerance * maxEdgeSquared) return std::nullopt;
    return TriangleFrame{a, b, c, n / areaTwice, areaTwice};
}

DVec3 Barycentric(const TriangleFrame& t, DVec3 p) noexcept {
    const auto delta = p - t.a;
    const double b = Dot(Cross(delta, t.c - t.a), t.normal) / t.areaTwice;
    const double c = Dot(Cross(t.b - t.a, delta), t.normal) / t.areaTwice;
    return {1 - b - c, b, c};
}

DVec3 ClosestOnSegment(DVec3 a, DVec3 b, DVec3 p) noexcept {
    const auto direction = b - a;
    const double square = LengthSquared(direction);
    return square == 0 ? a : a + Clamp(Dot(p - a, direction) / square, 0.0, 1.0) * direction;
}

struct Line {
    DVec3 origin, direction;
    double limit;
};

Line AsLine(const Ray& ray) noexcept { return {ToDouble(ray.origin), ToDouble(ray.direction), infinity}; }
Line AsLine(const Segment& s) noexcept {
    return {ToDouble(s.start), ToDouble(s.end) - ToDouble(s.start), 1};
}

HitResult PlaneIntersection(Line line, DVec3 normal, double d) noexcept {
    const double signedDistance = Dot(normal, line.origin) + d;
    const double denominator = Dot(normal, line.direction);
    if (Abs(denominator) <= parallelTolerance * Length(line.direction)) {
        const auto terms = ComponentMultiply(normal, line.origin);
        const auto limit = roundoff * (Abs(terms.x) + Abs(terms.y) + Abs(terms.z) + Abs(d));
        return Status(Abs(signedDistance) <= limit ? QueryStatus::coplanar : QueryStatus::miss);
    }
    const double t = -signedDistance / denominator;
    if (t < 0 || t > line.limit) return Status(QueryStatus::miss);
    return MakeHit(t, line.origin, line.direction, TryToFloat(normal));
}

struct SlabHit {
    double t{};
    DVec3 normal{};
    bool inside{};
    bool hasNormal{};
};

std::optional<SlabHit> Slabs(Line line, DVec3 minimum, DVec3 maximum) noexcept {
    const bool contained = InBounds(line.origin, minimum, maximum);
    if (contained) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (line.origin[axis] == minimum[axis] || line.origin[axis] == maximum[axis]) {
                DVec3 normal;
                normal[axis] = line.origin[axis] == minimum[axis] ? -1 : 1;
                return SlabHit{0, normal, false, true};
            }
        }
    }

    double enter = -infinity, exit = infinity;
    DVec3 enterNormal{}, exitNormal{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const double origin = line.origin[axis], direction = line.direction[axis];
        if (direction == 0) {
            if (origin < minimum[axis] || origin > maximum[axis]) return std::nullopt;
            continue;
        }
        const bool positive = direction > 0;
        const double nearBound = positive ? minimum[axis] : maximum[axis];
        const double farBound = positive ? maximum[axis] : minimum[axis];
        const double first = (nearBound - origin) / direction;
        const double last = (farBound - origin) / direction;
        if (first > enter) {
            enter = first;
            enterNormal = {};
            enterNormal[axis] = positive ? -1 : 1;
        }
        if (last < exit) {
            exit = last;
            exitNormal = {};
            exitNormal[axis] = positive ? 1 : -1;
        }
        if (enter > exit) return std::nullopt;
    }
    if (exit < 0 || enter > line.limit) return std::nullopt;
    if (contained) {
        if (exit > line.limit) return SlabHit{0, {}, true, false};
        return SlabHit{exit, exitNormal, true, true};
    }
    return SlabHit{enter, enterNormal, false, true};
}

HitResult BoxIntersection(Line line, const Aabb& box) noexcept {
    if (box.empty) return Status(QueryStatus::miss);
    const auto hit = Slabs(line, ToDouble(box.min), ToDouble(box.max));
    if (!hit) return Status(QueryStatus::miss);
    return MakeHit(hit->t, line.origin, line.direction,
                   hit->hasNormal ? TryToFloat(hit->normal) : std::nullopt, hit->inside);
}

DVec3 ToLocal(const Obb& box, DVec3 v) noexcept {
    return {Dot(ToDouble(box.axes[0]), v), Dot(ToDouble(box.axes[1]), v),
            Dot(ToDouble(box.axes[2]), v)};
}

std::optional<Plane> NormalizedPlane(DVec3 normal, double d) noexcept {
    const double length = Length(normal);
    if (!(length > 0 && IsFinite(length) && IsFinite(d))) return std::nullopt;
    const double offset = d / length;
    if (!detail::FitsFloat(offset)) return std::nullopt;
    const auto n = TryToFloat(normal / length);
    if (!n) return std::nullopt;
    return Plane{*n, static_cast<float>(offset)};
}

std::optional<Aabb> OutwardBounds(DVec3 lower, DVec3 upper) noexcept {
    auto lo = TryToFloat(lower);
    auto hi = TryToFloat(upper);
    if (!lo || !hi) return std::nullopt;
    constexpr float inf = std::numeric_limits<float>::infinity();
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if ((*lo)[axis] > lower[axis]) (*lo)[axis] = std::nextafter((*lo)[axis], -inf);
        if ((*hi)[axis] < upper[axis]) (*hi)[axis] = std::nextafter((*hi)[axis], inf);
    }
    return Aabb(*lo, *hi);
}
}

bool IsValid(const Ray& ray) noexcept { return IsFinite(ray.origin) && IsUnit(ray.direction); }
bool IsValid(const Segment& s) noexcept { return IsFinite(s.start) && IsFinite(s.end); }
bool IsValid(const Plane& p) noexcept { return IsUnit(p.normal) && IsFinite(p.d); }
bool IsValid(const Triangle& t) noexcept { return Frame(t).has_value(); }
bool IsValid(const Sphere& s) noexcept { return IsFinite(s.center) && IsFinite(s.radius) && s.radius >= 0; }
bool IsValid(const Aabb& box) noexcept {
    return box.empty || (IsFinite(box.min) && IsFinite(box.max) && InBounds(ToDouble(box.min),
                         ToDouble(box.min), ToDouble(box.max)));
}
bool IsValid(const Obb& box) noexcept {
    if (!IsFinite(box.center) || !IsFinite(box.halfExtents) || !Nonnegative(box.halfExtents)) return false;
    for (std::size_t i = 0; i < box.axes.size(); ++i) {
        if (!IsUnit(box.axes[i])) return false;
        for (std::size_t j = 0; j < i; ++j)
            if (Abs(Dot(ToDouble(box.axes[i]), ToDouble(box.axes[j]))) > unitTolerance) return false;
    }
    return true;
}

std::optional<Ray> TryRay(Vec3 origin, Vec3 direction) noexcept {
    const auto unit = TryNormalize(ToDouble(direction));
    if (!IsFinite(origin) || !unit) return std::nullopt;
    return Ray{origin, *TryToFloat(*unit)};
}
std::optional<Plane> TryPlane(Vec3 normal, float d) noexcept {
    return NormalizedPlane(ToDouble(normal), d);
}
std::optional<Plane> TryPlaneFromPoint(Vec3 normal, Vec3 point) noexcept {
    if (!IsFinite(point)) return std::nullopt;
    const auto n = ToDouble(normal);
    return NormalizedPlane(n, -Dot(n, ToDouble(point)));
}

HitResult Intersect(const Ray& ray, const Plane& plane) noexcept {
    if (!IsValid(ray) || !IsValid(plane)) return Status(QueryStatus::invalid);
    return PlaneIntersection(AsLine(ray), ToDouble(plane.normal), plane.d);
}
HitResult Intersect(const Segment& segment, const Plane& plane) noexcept {
    if (!IsValid(segment) || !IsValid(plane)) return Status(QueryStatus::invalid);
    return PlaneIntersection(AsLine(segment), ToDouble(plane.normal), plane.d);
}

HitResult Intersect(const Ray& ray, const Triangle& triangle, FaceCull cull) noexcept {
    const auto tri = Frame(triangle);
    if (!IsValid(ray) || !tri ||
        (cull != FaceCull::none && cull != FaceCull::back && cull != FaceCull::front))
        return Status(QueryStatus::invalid);
    const auto line = AsLine(ray);
    const double direction = Dot(line.direction, tri->normal);
    const auto relative = line.origin - tri->a;
    const double signedDistance = Dot(relative, tri->normal);
    if (Abs(direction) <= parallelTolerance) {
        const auto terms = ComponentMultiply(relative, tri->normal);
        const auto limit = roundoff * (Abs(terms.x) + Abs(terms.y) + Abs(terms.z));
        return Status(Abs(signedDistance) <= limit ? QueryStatus::coplanar : QueryStatus::miss);
    }
    if ((cull == FaceCull::back && direction > 0) || (cull == FaceCull::front && direction < 0))
        return Status(QueryStatus::miss);
    const double t = -signedDistance / direction;
    if (t < 0) return Status(QueryStatus::miss);
    const auto barycentric = Barycentric(*tri, line.origin + t * line.direction);
    if (!InBounds(barycentric, {-baryTolerance, -baryTolerance, -baryTolerance},
                                {1 + baryTolerance, 1 + baryTolerance, 1 + baryTolerance}))
        return Status(QueryStatus::miss);
    return MakeHit(t, line.origin, line.direction, TryToFloat(tri->normal), false, TryToFloat(barycentric));
}

HitResult Intersect(const Ray& ray, const Aabb& box) noexcept {
    if (!IsValid(ray) || !IsValid(box)) return Status(QueryStatus::invalid);
    return BoxIntersection(AsLine(ray), box);
}
HitResult Intersect(const Segment& segment, const Aabb& box) noexcept {
    if (!IsValid(segment) || !IsValid(box)) return Status(QueryStatus::invalid);
    return BoxIntersection(AsLine(segment), box);
}

HitResult Intersect(const Ray& ray, const Sphere& sphere) noexcept {
    if (!IsValid(ray) || !IsValid(sphere)) return Status(QueryStatus::invalid);
    const auto line = AsLine(ray);
    const auto offset = line.origin - ToDouble(sphere.center);
    const double a = LengthSquared(line.direction);
    const double halfB = Dot(offset, line.direction);
    const double radiusSquared = Square(static_cast<double>(sphere.radius));
    const double c = LengthSquared(offset) - radiusSquared;
    const double radial = a * radiusSquared;
    const double perpendicular = LengthSquared(Cross(offset, line.direction));
    double discriminant = radial - perpendicular;
    if (discriminant < -roundoff * Max(radial, perpendicular)) return Status(QueryStatus::miss);
    discriminant = Max(0.0, discriminant);
    const double root = std::sqrt(discriminant);
    const double q = -halfB - std::copysign(root, halfB);
    const double t0 = q / a;
    const double t1 = q == 0 ? -halfB / a : c / q;
    double t = Min(t0, t1);
    if (c == 0) t = 0;
    else if (t < 0) t = Max(t0, t1);
    if (t < 0) return Status(QueryStatus::miss);
    const auto unit = sphere.radius == 0 ? std::nullopt : TryNormalize(offset + t * line.direction);
    return MakeHit(t, line.origin, line.direction, unit ? TryToFloat(*unit) : std::nullopt, c < 0);
}
HitResult Intersect(const Ray& ray, const Obb& box) noexcept {
    if (!IsValid(ray) || !IsValid(box)) return Status(QueryStatus::invalid);
    const auto world = AsLine(ray);
    const Line local{ToLocal(box, world.origin - ToDouble(box.center)), ToLocal(box, world.direction), infinity};
    const auto extents = ToDouble(box.halfExtents);
    const auto hit = Slabs(local, -extents, extents);
    if (!hit) return Status(QueryStatus::miss);
    const auto n = ToDouble(box.axes[0]) * hit->normal.x + ToDouble(box.axes[1]) * hit->normal.y +
                   ToDouble(box.axes[2]) * hit->normal.z;
    return MakeHit(hit->t, world.origin, world.direction, hit->hasNormal ? TryToFloat(n) : std::nullopt, hit->inside);
}

std::optional<Aabb> TryUnion(const Aabb& a, const Aabb& b) noexcept {
    if (!IsValid(a) || !IsValid(b)) return std::nullopt;
    if (a.empty) return b;
    if (b.empty) return a;
    return Aabb(Min(a.min, b.min), Max(a.max, b.max));
}
std::optional<Aabb> TryExpand(const Aabb& box, Vec3 point) noexcept {
    if (!IsFinite(point)) return std::nullopt;
    return TryUnion(box, Aabb(point, point));
}
std::optional<bool> TryContains(const Aabb& box, Vec3 point) noexcept {
    if (!IsValid(box) || !IsFinite(point)) return std::nullopt;
    return !box.empty && InBounds(ToDouble(point), ToDouble(box.min), ToDouble(box.max));
}
std::optional<bool> TryContains(const Aabb& box, const Aabb& other) noexcept {
    if (!IsValid(box) || !IsValid(other)) return std::nullopt;
    return other.empty || (!box.empty && InBounds(ToDouble(other.min), ToDouble(box.min), ToDouble(box.max)) &&
                           InBounds(ToDouble(other.max), ToDouble(box.min), ToDouble(box.max)));
}
std::optional<bool> TryContains(const Sphere& sphere, Vec3 point) noexcept {
    if (!IsValid(sphere) || !IsFinite(point)) return std::nullopt;
    return LengthSquared(ToDouble(point) - ToDouble(sphere.center)) <= Square(static_cast<double>(sphere.radius));
}
std::optional<bool> TryContains(const Obb& box, Vec3 point) noexcept {
    if (!IsValid(box) || !IsFinite(point)) return std::nullopt;
    const auto extents = ToDouble(box.halfExtents);
    return InBounds(ToLocal(box, ToDouble(point) - ToDouble(box.center)), -extents, extents);
}
std::optional<bool> TryOverlap(const Aabb& a, const Aabb& b) noexcept {
    if (!IsValid(a) || !IsValid(b)) return std::nullopt;
    const auto lo = Max(a.min, b.min), hi = Min(a.max, b.max);
    return !a.empty && !b.empty && lo.x <= hi.x && lo.y <= hi.y && lo.z <= hi.z;
}
std::optional<bool> TryOverlap(const Aabb& box, const Sphere& sphere) noexcept {
    if (!IsValid(box) || !IsValid(sphere)) return std::nullopt;
    if (box.empty) return false;
    return TryContains(sphere, Clamp(sphere.center, box.min, box.max));
}
std::optional<bool> TryOverlap(const Sphere& a, const Sphere& b) noexcept {
    if (!IsValid(a) || !IsValid(b)) return std::nullopt;
    return LengthSquared(ToDouble(a.center) - ToDouble(b.center)) <= Square(static_cast<double>(a.radius) + b.radius);
}

std::optional<bool> TryOverlap(const Obb& a, const Obb& b) noexcept {
    if (!IsValid(a) || !IsValid(b)) return std::nullopt;
    const auto displacement = ToDouble(b.center) - ToDouble(a.center);
    const auto separates = [&](DVec3 axis) {
        if (LengthSquared(axis) <= Square(parallelTolerance)) return false;
        double radius{};
        for (std::size_t i = 0; i < 3; ++i) {
            radius += Abs(Dot(ToDouble(a.axes[i]), axis)) * a.halfExtents[i] +
                      Abs(Dot(ToDouble(b.axes[i]), axis)) * b.halfExtents[i];
        }
        const double distance = Abs(Dot(displacement, axis));
        return distance > radius + roundoff * Max(radius, distance);
    };
    for (std::size_t i = 0; i < 3; ++i) {
        if (separates(ToDouble(a.axes[i])) || separates(ToDouble(b.axes[i]))) return false;
        for (const auto axis : b.axes)
            if (separates(Cross(ToDouble(a.axes[i]), ToDouble(axis)))) return false;
    }
    return true;
}

std::optional<Vec3> TryClosestPoint(const Aabb& box, Vec3 point) noexcept {
    if (!IsValid(box) || box.empty || !IsFinite(point)) return std::nullopt;
    return Clamp(point, box.min, box.max);
}
std::optional<Vec3> TryCenter(const Aabb& box) noexcept {
    if (!IsValid(box) || box.empty) return std::nullopt;
    return TryToFloat((ToDouble(box.min) + ToDouble(box.max)) * 0.5);
}
std::optional<Vec3> TryExtents(const Aabb& box) noexcept {
    if (!IsValid(box) || box.empty) return std::nullopt;
    return TryToFloat((ToDouble(box.max) - ToDouble(box.min)) * 0.5);
}
std::optional<double> TrySurfaceArea(const Aabb& box) noexcept {
    if (!IsValid(box) || box.empty) return std::nullopt;
    const auto [x, y, z] = ToDouble(box.max) - ToDouble(box.min);
    return 2 * (x*y + y*z + z*x);
}
std::optional<Aabb> TryTransformBounds(const Mat4& affine, const Aabb& box) noexcept {
    if (!IsAffine(affine) || !IsValid(box)) return std::nullopt;
    if (box.empty) return box;
    // Sum the min and max contributions directly to avoid subtracting two large centers.
    DVec3 minimum, maximum;
    for (std::size_t row = 0; row < 3; ++row) {
        minimum[row] = maximum[row] = affine(row, 3);
        for (std::size_t col = 0; col < 3; ++col) {
            const double a = static_cast<double>(affine(row, col)) * box.min[col];
            const double b = static_cast<double>(affine(row, col)) * box.max[col];
            minimum[row] += Min(a, b);
            maximum[row] += Max(a, b);
        }
    }
    return OutwardBounds(minimum, maximum);
}

std::optional<double> TrySignedDistance(const Plane& plane, Vec3 point) noexcept {
    if (!IsValid(plane) || !IsFinite(point)) return std::nullopt;
    return Dot(ToDouble(plane.normal), ToDouble(point)) + plane.d;
}
std::optional<Vec3> TryProjectPoint(const Plane& plane, Vec3 point) noexcept {
    const auto distance = TrySignedDistance(plane, point);
    if (!distance) return std::nullopt;
    const auto normal = ToDouble(plane.normal);
    return TryToFloat(ToDouble(point) - (*distance / LengthSquared(normal)) * normal);
}
std::optional<Vec3> TryNormal(const Triangle& triangle) noexcept {
    const auto frame = Frame(triangle);
    return frame ? TryToFloat(frame->normal) : std::nullopt;
}
std::optional<double> TryArea(const Triangle& triangle) noexcept {
    const auto frame = Frame(triangle);
    if (!frame) return std::nullopt;
    return frame->areaTwice * 0.5;
}
std::optional<Vec3> TryBarycentric(const Triangle& triangle, Vec3 point) noexcept {
    const auto frame = Frame(triangle);
    if (!frame || !IsFinite(point)) return std::nullopt;
    return TryToFloat(Barycentric(*frame, ToDouble(point)));
}
std::optional<Vec3> TryClosestPoint(const Segment& segment, Vec3 point) noexcept {
    if (!IsValid(segment) || !IsFinite(point)) return std::nullopt;
    return TryToFloat(ClosestOnSegment(ToDouble(segment.start), ToDouble(segment.end), ToDouble(point)));
}
std::optional<Vec3> TryClosestPoint(const Triangle& triangle, Vec3 point) noexcept {
    const auto frame = Frame(triangle);
    if (!frame || !IsFinite(point)) return std::nullopt;
    const auto p = ToDouble(point);
    const auto projected = p - Dot(p - frame->a, frame->normal) * frame->normal;
    const auto barycentric = Barycentric(*frame, projected);
    if (barycentric.x >= 0 && barycentric.y >= 0 && barycentric.z >= 0) return TryToFloat(projected);

    auto result = ClosestOnSegment(frame->a, frame->b, p);
    double distance = LengthSquared(p - result);
    for (const auto& candidate : {ClosestOnSegment(frame->b, frame->c, p), ClosestOnSegment(frame->c, frame->a, p)}) {
        const double square = LengthSquared(p - candidate);
        if (square < distance) {
            result = candidate;
            distance = square;
        }
    }
    return TryToFloat(result);
}

std::optional<Frustum> TryExtractFrustum(const Mat4& vp) noexcept {
    const auto inverse = detail::TryInverseWide(vp);
    if (!inverse) return std::nullopt;
    const auto& w = (*inverse)[3];
    // The eight clip corners must all lie in the positive, finite homogeneous half-space.
    const double radius = Abs(w[0]) + Abs(w[1]) + Abs(w[2]);
    if (w[3] - radius <= 1e-12 * (Abs(w[3]) + radius)) return std::nullopt;
    std::array<Plane, 6> planes{};
    for (std::size_t side = 0; side < planes.size(); ++side) {
        const auto axis = side / 2;
        const double sign = side % 2 == 0 ? 1 : -1;
        const auto component = [&](std::size_t col) { return vp(3, col) + sign * vp(axis, col); };
        const auto p = NormalizedPlane({component(0), component(1), component(2)}, component(3));
        if (!p) return std::nullopt;
        planes[side] = *p;
    }
    return Frustum(planes);
}

namespace {
template <class Radius>
Classification Classify(const Frustum& frustum, DVec3 center, Radius radius) noexcept {
    bool touches = false;
    for (const Plane& plane : frustum.Planes()) {
        const auto n = ToDouble(plane.normal);
        const auto terms = ComponentMultiply(n, center);
        const double distance = terms.x + terms.y + terms.z + plane.d;
        const double extent = radius(n);
        const double error = 8 * std::numeric_limits<float>::epsilon() *
            (Abs(terms.x) + Abs(terms.y) + Abs(terms.z) + Abs(static_cast<double>(plane.d)) + extent);
        if (distance < -extent - error) return Classification::outside;
        if (distance <= extent + error) touches = true;
    }
    return touches ? Classification::intersect : Classification::inside;
}
}

std::optional<Classification> TryClassify(const Frustum& frustum, Vec3 point) noexcept {
    if (!IsFinite(point)) return std::nullopt;
    return Classify(frustum, ToDouble(point), [](DVec3) { return 0.0; });
}
std::optional<Classification> TryClassify(const Frustum& frustum, const Sphere& sphere) noexcept {
    if (!IsValid(sphere)) return std::nullopt;
    return Classify(frustum, ToDouble(sphere.center),
                    [&](DVec3 n) { return sphere.radius * Length(n); });
}
std::optional<Classification> TryClassify(const Frustum& frustum, const Aabb& box) noexcept {
    if (!IsValid(box)) return std::nullopt;
    if (box.empty) return Classification::outside;
    const auto lower = ToDouble(box.min), upper = ToDouble(box.max);
    const auto extents = (upper - lower) * 0.5;
    return Classify(frustum, (lower + upper) * 0.5,
                    [&](DVec3 n) { return Dot(DVec3{Abs(n.x), Abs(n.y), Abs(n.z)}, extents); });
}
}
