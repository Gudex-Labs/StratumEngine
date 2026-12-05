#include "texture_pixels.hpp"
#include <array>
#include <iostream>
#include <vector>
using stratum::assets::bgra_top_down_to_opaque_rgba_bottom_up;
namespace {
using Pixel = std::array<std::uint8_t, 4>;
Pixel rgba(unsigned x, unsigned y) {
    // Asymmetric deterministic pattern, including nonopaque input pixels.
    return {static_cast<std::uint8_t>(x * 3 + y), static_cast<std::uint8_t>(x + y * 2),
            static_cast<std::uint8_t>(17 + x * 5 + y * 7), static_cast<std::uint8_t>(x ^ y)};
}
}
int main() {
    try {
        std::vector<std::uint8_t> pixels(STRATUM_TEXTURE_BYTES);
        for (unsigned y = 0; y < STRATUM_TEXTURE_SIDE; ++y)
            for (unsigned x = 0; x < STRATUM_TEXTURE_SIDE; ++x) {
                const auto p = rgba(x, y);
                const auto i = (y * STRATUM_TEXTURE_SIDE + x) * 4u;
                pixels[i] = p[2]; pixels[i+1] = p[1]; pixels[i+2] = p[0]; pixels[i+3] = p[3];
            }
        bgra_top_down_to_opaque_rgba_bottom_up(pixels);
        for (unsigned y = 0; y < STRATUM_TEXTURE_SIDE; ++y)
            for (unsigned x = 0; x < STRATUM_TEXTURE_SIDE; ++x) {
                auto expected = rgba(x, STRATUM_TEXTURE_SIDE - 1 - y);
                expected[3] = 255;
                const auto i = (y * STRATUM_TEXTURE_SIDE + x) * 4u;
                if (!std::equal(expected.begin(), expected.end(), pixels.data() + i))
                    throw std::runtime_error("Incorrect channel, orientation or alpha conversion");
            }
        for (auto size : {std::size_t{0}, pixels.size()-1, pixels.size()+1}) {
            std::vector<std::uint8_t> invalid(size, 123);
            bool rejected = false;
            try { bgra_top_down_to_opaque_rgba_bottom_up(invalid); }
            catch (const std::invalid_argument&) { rejected = true; }
            if (!rejected || !std::all_of(invalid.begin(), invalid.end(), [](auto v){ return v == 123; }))
                throw std::runtime_error("Invalid size was not rejected without mutation");
        }
        std::cout << "PASS all 65536 BGRA pixels, bottom-up RGBA, opaque alpha, invalid sizes\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
