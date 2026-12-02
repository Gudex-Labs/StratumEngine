#pragma once

#include <stratum/math/math.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace stratum::math::test {
inline constexpr std::uint64_t seed = 0x5712ba91;
inline constexpr std::size_t cases = 1200;
inline constexpr double absTol = 1e-5, relTol = 1e-5;

struct Check {
    std::string_view group;
    std::size_t index{};
    std::string input;

    template <class... T> void Case(std::size_t row, T... values) {
        index = row;
        std::ostringstream text;
        text << std::setprecision(17);
        ((text << values << ' '), ...);
        input = text.str();
    }

    [[noreturn]] void Fail(std::string_view label, std::string_view detail = {}) const {
        std::ostringstream msg;
        msg << group << " seed=0x" << std::hex << seed << std::dec << " case=" << index
            << " input=[" << input << "] " << label << ' ' << detail;
        throw std::runtime_error(msg.str());
    }
    void That(bool actual, std::string_view label) const {
        if (!actual) Fail(label, "expected=true actual=false");
    }
    template <class T> const T& Value(const std::optional<T>& result, std::string_view label) const {
        That(result.has_value(), label);
        return *result;
    }

    double Near(double actual, double expected, std::string_view label,
                double absolute = absTol, double relative = relTol) const {
        const double error = std::abs(actual - expected);
        const double tolerance = std::max(absolute, relative * std::max(std::abs(expected), std::abs(actual)));
        if (!std::isfinite(actual) || !std::isfinite(expected) || error > tolerance) {
            std::ostringstream msg;
            msg << std::setprecision(17) << "actual=" << actual << " expected=" << expected
                << " abs_error=" << error << " tolerance=" << tolerance;
            Fail(label, msg.str());
        }
        return error;
    }
    template <std::floating_point A, std::floating_point B, std::size_t N>
    double Near(Vector<A, N> actual, Vector<B, N> expected, std::string_view label,
                double absolute = absTol, double relative = relTol) const {
        double maxError = 0;
        for (std::size_t i = 0; i < N; ++i)
            maxError = std::max(maxError, Near(actual[i], expected[i], label, absolute, relative));
        return maxError;
    }

    static void Metric(std::string_view group, std::size_t count, std::string_view name, double value) {
        std::cout << std::setprecision(10) << "METRIC " << group << " samples=" << count
                  << ' ' << name << '=' << value << '\n';
    }
};

inline float Uniform(Random& r, float lower = -1, float upper = 1) {
    return r.TryUniformFloat(lower, upper).value();
}
inline Vec3 UniformVec(Random& r, float lower = -1, float upper = 1) {
    return {Uniform(r, lower, upper), Uniform(r, lower, upper), Uniform(r, lower, upper)};
}

inline constexpr float nan = std::numeric_limits<float>::quiet_NaN();
inline constexpr float inf = std::numeric_limits<float>::infinity();

void Scalar(Check&);
void Vectors(Check&);
void Matrices(Check&);
void Inverses(Check&);
void Quaternions(Check&);
void Euler(Check&);
void Interpolation(Check&);
void Trs(Check&);
void RayFaces(Check&);
void RayBounds(Check&);
void Bounds(Check&);
void Geometry(Check&);
void Projection(Check&);
void Camera(Check&);
void Frusta(Check&);
void Basis(Check&);
void RandomCases(Check&);
void Batches(Check&);
}
