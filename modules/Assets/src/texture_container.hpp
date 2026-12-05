#pragma once
#include <stratum/texture_settings.hpp>
#include <array>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>
namespace stratum::assets {
struct TextureInfo {
    uint32_t width{}, height{}, format{};
    StratumTextureSettings settings=default_texture_settings;
    uint32_t stride() const;
    uint32_t bytes() const;
};
struct TextureImage {
    TextureInfo info;
    std::vector<uint8_t> pixels;
};
using TextureHeader = std::array<uint8_t, 20>;
inline constexpr std::string_view magicV1 = "STRTEX01", magicV2 = "STRTEX02", magicV3 = "STRTEX03";
inline constexpr uint64_t byteLimit = 256ull * 1024 * 1024;

inline uint32_t read_u32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

inline TextureInfo read_header(std::istream& stream, uintmax_t length) {
    std::array<char, 8> magic{};
    if (!stream.read(magic.data(), magic.size())) throw std::invalid_argument("Invalid texture signature");
    const std::string_view version(magic.data(), magic.size());
    TextureInfo info{STRATUM_TEXTURE_SIDE, STRATUM_TEXTURE_SIDE, STRATUM_TEXTURE_SRGBA8};
    auto headerSize = magic.size();
    if (version == magicV2 || version == magicV3) {
        std::array<uint8_t, 12> fields{};
        if (!stream.read(reinterpret_cast<char*>(fields.data()), fields.size())) throw std::invalid_argument("Truncated texture header");
        info = {read_u32(fields.data()), read_u32(fields.data() + 4), read_u32(fields.data() + 8)};
        headerSize += fields.size();
        if(version==magicV3){
            std::array<uint8_t,28> config{};
            if(!stream.read(reinterpret_cast<char*>(config.data()),config.size()))throw std::invalid_argument("Truncated texture settings");
            info.settings={read_u32(config.data()),read_u32(config.data()+4),read_u32(config.data()+8),read_u32(config.data()+12),read_u32(config.data()+16),read_u32(config.data()+20),read_u32(config.data()+24)};
            if(!valid_settings(info.settings)||(info.settings.flip_green&&info.format!=STRATUM_TEXTURE_LINEAR_RGBA8))throw std::invalid_argument("Invalid texture settings");
            headerSize+=config.size();
        }
    } else if (version != magicV1) {
        throw std::invalid_argument("Invalid texture signature");
    }
    if (length != headerSize + info.bytes()) throw std::invalid_argument("Invalid texture payload size");
    return info;
}

inline uint32_t TextureInfo::stride() const {
    if (format < STRATUM_TEXTURE_SRGBA8 || format > STRATUM_TEXTURE_LINEAR_RGBA16F)
        throw std::invalid_argument("Invalid texture pixel format");
    if (!width || width > STRATUM_TEXTURE_MAX_SIDE || !height || height > STRATUM_TEXTURE_MAX_SIDE)
        throw std::invalid_argument("Texture axes must be in 1..8192");
    return width * (format == STRATUM_TEXTURE_LINEAR_RGBA16F ? 8u : 4u);
}

inline uint32_t TextureInfo::bytes() const {
    const auto count = uint64_t(stride()) * height;
    if (count > byteLimit) throw std::invalid_argument("Decoded texture exceeds 256 MiB");
    return static_cast<uint32_t>(count);
}

inline TextureHeader texture_header(const TextureInfo& info) {
    (void)info.bytes();
    TextureHeader header{};
    std::copy(magicV2.begin(), magicV2.end(), header.begin());
    const std::array fields{info.width, info.height, info.format};
    for (size_t i = 0; i < fields.size(); ++i)
        for (unsigned b = 0; b < 4; ++b) header[8 + i * 4 + b] = static_cast<uint8_t>(fields[i] >> (b * 8));
    return header;
}

inline std::vector<uint8_t> texture_settings_header(const TextureInfo& info){
    const auto header=texture_header(info);
    if(!valid_settings(info.settings)||(info.settings.flip_green&&info.format!=STRATUM_TEXTURE_LINEAR_RGBA8))throw std::invalid_argument("Invalid texture settings");
    std::vector<uint8_t> result(header.begin(),header.end());
    std::copy(magicV3.begin(),magicV3.end(),result.begin());
    for(auto value:settings_words(info.settings))for(unsigned b=0;b<4;++b)result.push_back(static_cast<uint8_t>(value>>(8*b)));
    return result;
}

inline TextureInfo read_texture_info(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return read_header(stream, std::filesystem::file_size(path));
}

inline TextureImage read_texture(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    const auto info = read_header(stream, std::filesystem::file_size(path));
    const bool versionOne = stream.tellg() == std::streamoff(8);
    TextureImage image{info, std::vector<uint8_t>(info.bytes())};
    if (!stream.read(reinterpret_cast<char*>(image.pixels.data()), image.pixels.size()))
        throw std::invalid_argument("Truncated texture payload");
    if (versionOne) {
        for (size_t i = 3; i < image.pixels.size(); i += 4) {
            if (image.pixels[i] != 255) throw std::invalid_argument("Expected opaque alpha on a v1 texture");
        }
    }
    return image;
}

}
