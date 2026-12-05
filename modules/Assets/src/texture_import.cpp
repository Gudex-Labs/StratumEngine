#include "texture_import.hpp"

#include <Windows.h>
#include <DirectXTex.h>
#include <algorithm>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string_view>

namespace stratum::assets {
namespace {
namespace dx = DirectX;
constexpr std::string_view magicV1 = "STRTEX01", magicV2 = "STRTEX02";
constexpr uint64_t byteLimit = 256ull * 1024 * 1024;

void verify(HRESULT result, const char* message) {
    if (FAILED(result)) throw std::invalid_argument(message);
}

struct ComScope {
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ComScope() { if (result != RPC_E_CHANGED_MODE) verify(result, "Cannot start the WIC imaging apartment"); }
    ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); }
};

uint32_t read_u32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

TextureInfo read_header(std::ifstream& stream, uintmax_t length) {
    std::array<char, 8> magic{};
    if (!stream.read(magic.data(), magic.size())) throw std::invalid_argument("Invalid texture signature");
    const std::string_view version(magic.data(), magic.size());
    TextureInfo info{STRATUM_TEXTURE_SIDE, STRATUM_TEXTURE_SIDE, STRATUM_TEXTURE_SRGBA8};
    auto headerSize = magic.size();
    if (version == magicV2) {
        std::array<uint8_t, 12> fields{};
        if (!stream.read(reinterpret_cast<char*>(fields.data()), fields.size())) throw std::invalid_argument("Truncated texture header");
        info = {read_u32(fields.data()), read_u32(fields.data() + 4), read_u32(fields.data() + 8)};
        headerSize += fields.size();
    } else if (version != magicV1) {
        throw std::invalid_argument("Invalid texture signature");
    }
    if (length != headerSize + info.bytes()) throw std::invalid_argument("Invalid texture payload size");
    return info;
}

DXGI_FORMAT pixel_format(uint32_t format) {
    if (format == STRATUM_TEXTURE_LINEAR_RGBA16F) return DXGI_FORMAT_R16G16B16A16_FLOAT;
    return format == STRATUM_TEXTURE_SRGBA8 ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
}

std::vector<uint8_t> packed_pixels(const dx::Image& image, const TextureInfo& info) {
    const auto stride = info.stride();
    if (image.width != info.width || image.height != info.height || image.rowPitch < stride)
        throw std::invalid_argument("Unexpected DirectXTex image layout");
    std::vector<uint8_t> pixels(info.bytes());
    for (size_t y = 0; y < image.height; ++y)
        std::copy_n(image.pixels + y * image.rowPitch, stride, pixels.data() + y * stride);
    return pixels;
}

std::vector<uint8_t> legacy_resize(const TextureInfo& input, std::span<const uint8_t> pixels, uint32_t size) {
    const ComScope com;
    dx::Image view{input.width, input.height, pixel_format(input.format),
                   input.stride(), pixels.size(), const_cast<uint8_t*>(pixels.data())};
    dx::ScratchImage resized, converted;
    if (view.width != size || view.height != size) {
        verify(dx::Resize(view, size, size, dx::TEX_FILTER_LINEAR, resized), "Cannot resize the compatibility texture");
        view = *resized.GetImage(0, 0, 0);
    }
    const TextureInfo info{size, size, STRATUM_TEXTURE_SRGBA8};
    if (view.format != pixel_format(info.format)) {
        verify(dx::Convert(view, pixel_format(info.format), dx::TEX_FILTER_DEFAULT, .5f, converted),
               "Cannot convert the compatibility texture to sRGB");
        view = *converted.GetImage(0, 0, 0);
    }
    return packed_pixels(view, info);
}
}

uint32_t TextureInfo::stride() const {
    if (format < STRATUM_TEXTURE_SRGBA8 || format > STRATUM_TEXTURE_LINEAR_RGBA16F)
        throw std::invalid_argument("Invalid texture pixel format");
    if (!width || width > STRATUM_TEXTURE_MAX_SIDE || !height || height > STRATUM_TEXTURE_MAX_SIDE)
        throw std::invalid_argument("Texture axes must be in 1..8192");
    return width * (format == STRATUM_TEXTURE_LINEAR_RGBA16F ? 8u : 4u);
}

uint32_t TextureInfo::bytes() const {
    const auto count = uint64_t(stride()) * height;
    if (count > byteLimit) throw std::invalid_argument("Decoded texture exceeds 256 MiB");
    return static_cast<uint32_t>(count);
}

TextureHeader texture_header(const TextureInfo& info) {
    (void)info.bytes();
    TextureHeader header{};
    std::copy(magicV2.begin(), magicV2.end(), header.begin());
    const std::array fields{info.width, info.height, info.format};
    for (size_t i = 0; i < fields.size(); ++i)
        for (unsigned b = 0; b < 4; ++b) header[8 + i * 4 + b] = static_cast<uint8_t>(fields[i] >> (b * 8));
    return header;
}

TextureInfo read_texture_info(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return read_header(stream, std::filesystem::file_size(path));
}

TextureImage read_texture(const std::filesystem::path& path) {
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

TextureImage decode_texture(const std::filesystem::path& source, bool linear) {
    const auto size = std::filesystem::file_size(source);
    if (!size || size > byteLimit) throw std::invalid_argument("Texture source must be within 256 MiB");
    std::ifstream stream(source, std::ios::binary);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) throw std::invalid_argument("Cannot read texture source");

    auto extension = source.extension().wstring();
    std::ranges::transform(extension, extension.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(c >= L'A' && c <= L'Z' ? c + (L'a' - L'A') : c);
    });
    const bool hdr = extension == L".hdr", dds = extension == L".dds", tga = extension == L".tga";
    if (!hdr && !dds && !tga) {
        constexpr std::array<uint8_t, 8> png{137, 80, 78, 71, 13, 10, 26, 10};
        constexpr std::array<uint8_t, 2> jpeg{255, 216}, bmp{'B', 'M'};
        const auto starts_with = [&](std::span<const uint8_t> signature) {
            return bytes.size() >= signature.size() && std::equal(signature.begin(), signature.end(), bytes.begin());
        };
        if (!((extension == L".png" && starts_with(png)) ||
              ((extension == L".jpg" || extension == L".jpeg") && starts_with(jpeg)) ||
              (extension == L".bmp" && starts_with(bmp))))
            throw std::invalid_argument("Image signature does not match PNG, JPEG or BMP extension");
    }

    const ComScope com;
    dx::TexMetadata metadata{};
    const auto* data = bytes.data();
    HRESULT header{};
    if (hdr) header = dx::GetMetadataFromHDRMemory(data, size, metadata);
    else if (dds) header = dx::GetMetadataFromDDSMemory(data, size, dx::DDS_FLAGS_IGNORE_MIPS, metadata);
    else if (tga) header = dx::GetMetadataFromTGAMemory(data, size, dx::TGA_FLAGS_NONE, metadata);
    else header = dx::GetMetadataFromWICMemory(data, size, dx::WIC_FLAGS_IGNORE_SRGB, metadata);
    verify(header, "DirectXTex could not read the image metadata");
    if (metadata.dimension != dx::TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1 || metadata.IsCubemap())
        throw std::invalid_argument("Expected a single 2D texture");
    if (!metadata.width || !metadata.height || metadata.width > STRATUM_TEXTURE_MAX_SIDE || metadata.height > STRATUM_TEXTURE_MAX_SIDE)
        throw std::invalid_argument("Texture axes must be in 1..8192");
    if (uint64_t(metadata.width) * metadata.height * dx::BitsPerPixel(metadata.format) / 8 > byteLimit)
        throw std::invalid_argument("Decoded source exceeds 256 MiB");
    const bool floatingPoint = hdr || (dds && (metadata.format == DXGI_FORMAT_BC6H_UF16 ||
        metadata.format == DXGI_FORMAT_BC6H_SF16 || metadata.format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
        metadata.format == DXGI_FORMAT_R32G32B32A32_FLOAT));
    const auto format = floatingPoint ? STRATUM_TEXTURE_LINEAR_RGBA16F :
        (linear ? STRATUM_TEXTURE_LINEAR_RGBA8 : STRATUM_TEXTURE_SRGBA8);
    const TextureInfo info{static_cast<uint32_t>(metadata.width), static_cast<uint32_t>(metadata.height), static_cast<uint32_t>(format)};
    (void)info.bytes();

    dx::ScratchImage decoded, decompressed, converted, flipped;
    HRESULT decode{};
    if (hdr) decode = dx::LoadFromHDRMemory(data, size, nullptr, decoded);
    else if (dds) decode = dx::LoadFromDDSMemory(data, size, dx::DDS_FLAGS_IGNORE_MIPS, nullptr, decoded);
    else if (tga) decode = dx::LoadFromTGAMemory(data, size, dx::TGA_FLAGS_NONE, nullptr, decoded);
    else decode = dx::LoadFromWICMemory(data, size, dx::WIC_FLAGS_IGNORE_SRGB, nullptr, decoded);
    verify(decode, "DirectXTex could not decode the image");
    auto view = *decoded.GetImage(0, 0, 0);
    if (dx::IsCompressed(view.format)) {
        verify(dx::Decompress(view, DXGI_FORMAT_UNKNOWN, decompressed), "DirectXTex could not decompress the DDS image");
        view = *decompressed.GetImage(0, 0, 0);
    }
    // Color-space tags describe the asset. Channel conversion preserves encoded LDR channel values.
    view.format = dx::MakeLinear(view.format);
    const auto target = dx::MakeLinear(pixel_format(info.format));
    if (view.format != target) {
        verify(dx::Convert(view, target, dx::TEX_FILTER_DEFAULT, .5f, converted), "DirectXTex could not convert the pixel layout");
        view = *converted.GetImage(0, 0, 0);
    }
    verify(dx::FlipRotate(view, dx::TEX_FR_FLIP_VERTICAL, flipped), "DirectXTex could not normalize image row order");
    return {info, packed_pixels(*flipped.GetImage(0, 0, 0), info)};
}

std::vector<uint8_t> legacy_albedo(const TextureInfo& info, std::span<const uint8_t> source) {
    auto pixels = legacy_resize(info, source, STRATUM_TEXTURE_SIDE);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    return pixels;
}

std::vector<uint8_t> texture_thumbnail(const TextureInfo& info, std::span<const uint8_t> source) {
    return legacy_resize(info, source, 64);
}
}
