#pragma once

#include <stratum/math/matrix.hpp>

namespace stratum::math {
struct Ray { Vec3 origin{}; Vec3 direction{Forward}; };
struct Segment { Vec3 start{}, end{}; };
struct Plane { Vec3 normal{Up}; float d{}; };
struct Triangle { Vec3 a{}, b{}, c{}; };
struct Sphere { Vec3 center{}; float radius{}; };

struct Aabb {
    Vec3 min{}, max{};
    bool empty{true};

    constexpr Aabb() noexcept = default;
    constexpr Aabb(Vec3 minimum, Vec3 maximum) noexcept : min{minimum}, max{maximum}, empty(false) {}
};

struct Obb {
    Vec3 center{}, halfExtents{};
    std::array<Vec3, 3> axes{Forward, Left, Up};
};

enum class QueryStatus { miss, hit, coplanar, invalid };
enum class FaceCull { none, back, front };
struct HitResult {
    QueryStatus status{QueryStatus::miss};
    double t{};
    Vec3 point{};
    std::optional<Vec3> normal;
    std::optional<Vec3> barycentric;
    bool startedInside{};
};

bool IsValid(const Ray& ray) noexcept;
bool IsValid(const Segment& segment) noexcept;
bool IsValid(const Plane& plane) noexcept;
bool IsValid(const Triangle& triangle) noexcept;
bool IsValid(const Sphere& sphere) noexcept;
bool IsValid(const Aabb& bounds) noexcept;
bool IsValid(const Obb& box) noexcept;
[[nodiscard]] std::optional<Ray> TryRay(Vec3 origin, Vec3 direction) noexcept;
[[nodiscard]] std::optional<Plane> TryPlane(Vec3 normal, float d) noexcept;
[[nodiscard]] std::optional<Plane> TryPlaneFromPoint(Vec3 normal, Vec3 point) noexcept;

[[nodiscard]] HitResult Intersect(const Ray& ray, const Plane& plane) noexcept;
[[nodiscard]] HitResult Intersect(const Ray& ray, const Triangle& triangle,
                                  FaceCull cull = FaceCull::none) noexcept;
[[nodiscard]] HitResult Intersect(const Ray& ray, const Aabb& box) noexcept;
[[nodiscard]] HitResult Intersect(const Ray& ray, const Sphere& sphere) noexcept;
[[nodiscard]] HitResult Intersect(const Ray& ray, const Obb& box) noexcept;
[[nodiscard]] HitResult Intersect(const Segment& segment, const Plane& plane) noexcept;
[[nodiscard]] HitResult Intersect(const Segment& segment, const Aabb& box) noexcept;

[[nodiscard]] std::optional<Aabb> TryUnion(const Aabb& a, const Aabb& b) noexcept;
[[nodiscard]] std::optional<Aabb> TryExpand(const Aabb& box, Vec3 point) noexcept;
[[nodiscard]] std::optional<bool> TryContains(const Aabb& box, Vec3 point) noexcept;
[[nodiscard]] std::optional<bool> TryContains(const Aabb& box, const Aabb& other) noexcept;
[[nodiscard]] std::optional<bool> TryContains(const Sphere& sphere, Vec3 point) noexcept;
[[nodiscard]] std::optional<bool> TryContains(const Obb& box, Vec3 point) noexcept;
[[nodiscard]] std::optional<bool> TryOverlap(const Aabb& a, const Aabb& b) noexcept;
[[nodiscard]] std::optional<bool> TryOverlap(const Aabb& box, const Sphere& sphere) noexcept;
[[nodiscard]] std::optional<bool> TryOverlap(const Sphere& a, const Sphere& b) noexcept;
[[nodiscard]] std::optional<bool> TryOverlap(const Obb& a, const Obb& b) noexcept;
[[nodiscard]] std::optional<Vec3> TryClosestPoint(const Aabb& box, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryCenter(const Aabb& box) noexcept;
[[nodiscard]] std::optional<Vec3> TryExtents(const Aabb& box) noexcept;
[[nodiscard]] std::optional<double> TrySurfaceArea(const Aabb& box) noexcept;
[[nodiscard]] std::optional<Aabb> TryTransformBounds(const Mat4& affine, const Aabb& box) noexcept;

[[nodiscard]] std::optional<double> TrySignedDistance(const Plane& plane, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryProjectPoint(const Plane& plane, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryNormal(const Triangle& triangle) noexcept;
[[nodiscard]] std::optional<double> TryArea(const Triangle& triangle) noexcept;
[[nodiscard]] std::optional<Vec3> TryBarycentric(const Triangle& triangle, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryClosestPoint(const Segment& segment, Vec3 point) noexcept;
[[nodiscard]] std::optional<Vec3> TryClosestPoint(const Triangle& triangle, Vec3 point) noexcept;

enum class FrustumSide : std::size_t { left, right, bottom, top, nearPlane, farPlane };
enum class Classification { outside, intersect, inside };

class Frustum {
public:
    const Plane& operator[](FrustumSide side) const {
        return planes_.at(static_cast<std::size_t>(side));
    }
    const std::array<Plane, 6>& Planes() const noexcept { return planes_; }

private:
    explicit Frustum(std::array<Plane, 6> planes) noexcept : planes_(planes) {}
    friend std::optional<Frustum> TryExtractFrustum(const Mat4&) noexcept;
    std::array<Plane, 6> planes_;
};

[[nodiscard]] std::optional<Frustum> TryExtractFrustum(const Mat4& viewProjection) noexcept;
[[nodiscard]] std::optional<Classification> TryClassify(const Frustum& frustum, Vec3 point) noexcept;
[[nodiscard]] std::optional<Classification> TryClassify(const Frustum& frustum, const Sphere& sphere) noexcept;
[[nodiscard]] std::optional<Classification> TryClassify(const Frustum& frustum, const Aabb& box) noexcept;
}
