#pragma once
#include <stratum/texture_asset.h>
#include <array>
#include <filesystem>
#include <span>
#include <vector>

namespace stratum::assets {
struct TextureInfo {
    uint32_t width{}, height{}, format{};
    uint32_t stride() const;
    uint32_t bytes() const;
};
struct TextureImage {
    TextureInfo info;
    std::vector<uint8_t> pixels;
};
using TextureHeader = std::array<uint8_t, 20>;
TextureHeader texture_header(const TextureInfo&);
TextureInfo read_texture_info(const std::filesystem::path& path);
TextureImage read_texture(const std::filesystem::path& path);
TextureImage decode_texture(const std::filesystem::path& source, bool linear = false);
std::vector<uint8_t> legacy_albedo(const TextureInfo&, std::span<const uint8_t>);
std::vector<uint8_t> texture_thumbnail(const TextureInfo&, std::span<const uint8_t>);
}
