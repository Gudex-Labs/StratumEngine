#undef NOMINMAX
#include <Windows.h>
#include <stratum/math/math.hpp>

namespace {
using namespace stratum::math;
constexpr Aabb box{{1, 2, 3}, {4, 5, 6}};
static_assert(box.min == Vec3{1, 2, 3} && box.max == Vec3{4, 5, 6});
static_assert(static_cast<std::size_t>(FrustumSide::nearPlane) == 4);
static_assert(static_cast<std::size_t>(FrustumSide::farPlane) == 5);
}
