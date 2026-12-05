#pragma once
#include "texture_container.hpp"
#include <span>
namespace stratum::assets {
TextureImage prepare_texture(TextureImage);
TextureImage inspect_texture(TextureImage,uint32_t mip,uint32_t channel);
TextureImage decode_texture(const std::filesystem::path& source, bool linear = false);
std::vector<uint8_t> legacy_albedo(const TextureInfo&, std::span<const uint8_t>);
std::vector<uint8_t> texture_thumbnail(const TextureInfo&, std::span<const uint8_t>);
}
