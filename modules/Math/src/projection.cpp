#include <stratum/math/projection.hpp>

#include "internal.hpp"

namespace stratum::math {
namespace {
constexpr double clipTolerance = 8 * std::numeric_limits<float>::epsilon();

bool ValidDepth(float nearCm, float farCm) noexcept {
    return IsFinite(nearCm) && IsFinite(farCm) && nearCm > 0 && nearCm < farCm;
}
bool ValidViewport(Viewport v) noexcept {
    return IsFinite(v.left) && IsFinite(v.top) && IsFinite(v.width) && IsFinite(v.height) &&
           v.width > 0 && v.height > 0 && detail::FitsFloat(static_cast<double>(v.left) + v.width) &&
           detail::FitsFloat(static_cast<double>(v.top) + v.height);
}
std::optional<DVec3> DivideByW(detail::Wide4 point) noexcept {
    if (!IsFinite(point) || point.w <= 1e-12 * detail::MaxAbs(point)) return std::nullopt;
    const DVec3 divided{point.x / point.w, point.y / point.w, point.z / point.w};
    return IsFinite(divided) ? std::optional{divided} : std::nullopt;
}

std::optional<DVec3> UnprojectWide(Vec3 pixelDepth, const detail::WideMatrix4& inverse,
                                   Viewport viewport) noexcept {
    const detail::Wide4 ndc{
        2 * (static_cast<double>(pixelDepth.x) - viewport.left) / viewport.width - 1,
        1 - 2 * (static_cast<double>(pixelDepth.y) - viewport.top) / viewport.height,
        2.0 * pixelDepth.z - 1, 1};
    detail::Wide4 result;
    for (std::size_t row = 0; row < 4; ++row)
        for (std::size_t col = 0; col < 4; ++col) result[row] += inverse[row][col] * ndc[col];
    return DivideByW(result);
}
}

std::optional<Mat4> TryLookAtRH(Vec3 eye, Vec3 target, Vec3 upHint) noexcept {
    if (!IsFinite(eye) || !IsFinite(target)) return std::nullopt;
    const auto e = ToDouble(eye);
    const auto f = TryNormalize(ToDouble(target) - e);
    const auto u = TryNormalize(ToDouble(upHint));
    if (!f || !u) return std::nullopt;
    const auto cross = Cross(*f, *u);
    if (Length(cross) <= 1e-7) return std::nullopt;
    const auto r = *TryNormalize(cross);
    const auto correctedUp = Cross(r, *f);
    const std::array<DVec3, 3> rows{r, correctedUp, -*f};
    auto matrix = Mat4::Identity();
    for (std::size_t row = 0; row < 3; ++row) {
        const double offset = -Dot(rows[row], e);
        if (!detail::FitsFloat(offset)) return std::nullopt;
        for (std::size_t col = 0; col < 3; ++col) matrix(row, col) = static_cast<float>(rows[row][col]);
        matrix(row, 3) = static_cast<float>(offset);
    }
    return matrix;
}

std::optional<Mat4> TryPerspectiveRH_NO(float fov, float aspect, float nearCm, float farCm) noexcept {
    if (!ValidDepth(nearCm, farCm) || !IsFinite(aspect) || aspect <= 0 ||
        !(fov > 0 && fov < Pi<double>)) return std::nullopt;
    const double n = nearCm, f = farCm;
    const double s = 1 / std::tan(static_cast<double>(fov) / 2);
    const double a = s / aspect, z = -(f + n) / (f - n), t = -2 * f * n / (f - n);
    if (!detail::FitsFloat(a) || !detail::FitsFloat(s) || !detail::FitsFloat(z) || !detail::FitsFloat(t))
        return std::nullopt;
    Mat4 matrix;
    matrix(0, 0) = static_cast<float>(a);
    matrix(1, 1) = static_cast<float>(s);
    matrix(2, 2) = static_cast<float>(z);
    matrix(2, 3) = static_cast<float>(t);
    matrix(3, 2) = -1;
    // At extreme far/near ratios rounding can collapse the finite far plane.
    if (matrix(0, 0) == 0 || matrix(1, 1) == 0 || matrix(2, 3) == 0 || matrix(2, 2) == -1)
        return std::nullopt;
    return matrix;
}

std::optional<Mat4> TryOrthographicRH_NO(float left, float right, float bottom, float top,
                                         float nearCm, float farCm) noexcept {
    if (!ValidDepth(nearCm, farCm) || !IsFinite(left) || !IsFinite(right) || !IsFinite(bottom) ||
        !IsFinite(top) || !(left < right && bottom < top)) return std::nullopt;
    const double width = static_cast<double>(right) - left;
    const double height = static_cast<double>(top) - bottom;
    const double depth = static_cast<double>(farCm) - nearCm;
    const std::array<double, 3> scales{2 / width, 2 / height, -2 / depth};
    const std::array<double, 3> offsets{-(static_cast<double>(right) + left) / width,
                                        -(static_cast<double>(top) + bottom) / height,
                                        -(static_cast<double>(farCm) + nearCm) / depth};
    auto matrix = Mat4::Identity();
    for (std::size_t i = 0; i < 3; ++i) {
        if (!detail::FitsFloat(scales[i]) || !detail::FitsFloat(offsets[i])) return std::nullopt;
        matrix(i, i) = static_cast<float>(scales[i]);
        matrix(i, 3) = static_cast<float>(offsets[i]);
        if (matrix(i, i) == 0) return std::nullopt;
    }
    return matrix;
}

std::optional<Vec3> TryProjectPoint(const Mat4& matrix, Vec3 point) noexcept {
    if (!IsFinite(matrix) || !IsFinite(point)) return std::nullopt;
    const auto ndc = DivideByW(detail::MultiplyWide(matrix, {point.x, point.y, point.z, 1}));
    return ndc ? TryToFloat(*ndc) : std::nullopt;
}

std::optional<ProjectedPoint> TryProject(Vec3 world, const Mat4& vp, Viewport viewport) noexcept {
    if (!IsFinite(world) || !IsFinite(vp) || !ValidViewport(viewport)) return std::nullopt;
    const auto ndc = DivideByW(detail::MultiplyWide(vp, {world.x, world.y, world.z, 1}));
    if (!ndc) return std::nullopt;
    const bool inside = detail::MaxAbs(*ndc) <= 1 + clipTolerance;
    const double depth = (ndc->z + 1) * 0.5;
    const auto pixelDepth = TryToFloat({viewport.left + (ndc->x + 1) * viewport.width * 0.5,
                                        viewport.top + (1 - ndc->y) * viewport.height * 0.5,
                                        Abs(ndc->z) <= 1 + clipTolerance ? Saturate(depth) : depth});
    return pixelDepth ? std::optional{ProjectedPoint{*pixelDepth, inside}} : std::nullopt;
}

std::optional<Vec3> TryUnproject(Vec3 pixelDepth, const Mat4& vp, Viewport viewport) noexcept {
    if (!IsFinite(pixelDepth) || !ValidViewport(viewport) || pixelDepth.z < 0 || pixelDepth.z > 1)
        return std::nullopt;
    const auto inverse = detail::TryInverseWide(vp);
    if (!inverse) return std::nullopt;
    const auto world = UnprojectWide(pixelDepth, *inverse, viewport);
    return world ? TryToFloat(*world) : std::nullopt;
}

std::optional<Ray> TryScreenRay(Vec2 pixel, const Mat4& vp, Viewport viewport) noexcept {
    if (!IsFinite(pixel) || !ValidViewport(viewport)) return std::nullopt;
    const auto inverse = detail::TryInverseWide(vp);
    if (!inverse) return std::nullopt;
    const auto near = UnprojectWide({pixel.x, pixel.y, 0}, *inverse, viewport);
    const auto far = UnprojectWide({pixel.x, pixel.y, 1}, *inverse, viewport);
    if (!near || !far) return std::nullopt;
    const auto origin = TryToFloat(*near);
    const auto direction = TryNormalize(*far - *near);
    if (!origin || !direction) return std::nullopt;
    return Ray{*origin, *TryToFloat(*direction)};
}
}
