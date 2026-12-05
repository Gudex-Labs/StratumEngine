#include "texture_pixels.hpp"
#include "texture_container.hpp"
#include <sstream>
#include <stratum/texture_settings.hpp>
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
        using namespace stratum::assets;
        const auto require=[](bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);};
        require(valid_settings(default_texture_settings),"Default texture settings invalid");
        auto settings=default_texture_settings;settings.max_size=1024;settings.filter=1;settings.address_u=2;settings.address_v=0;settings.anisotropy=8;
        require(valid_settings(settings),"Valid sampler settings rejected");
        require(limited_extent(4096,1536,1024)==std::pair{1024u,384u},"Aspect ratio must be preserved");
        require(limited_extent(1,8192,128)==std::pair{1u,128u},"Narrow texture dimension must remain nonzero");
        require(mip_count(3,2,true)==2&&mip_count(8192,1,true)==14&&mip_count(1024,256,false)==1,"Incorrect mip count");
        require(texture_storage(3,2,4,true)==28&&texture_storage(4,4,8,false)==128,"Incorrect mip memory estimate");
        for(unsigned i=0;i<7;++i){auto invalid=settings;switch(i){case 0:invalid.mipmaps=2;break;case 1:invalid.filter=3;break;case 2:invalid.address_u=3;break;case 3:invalid.address_v=3;break;case 4:invalid.max_size=123;break;case 5:invalid.flip_green=2;break;case 6:invalid.anisotropy=3;break;}require(!valid_settings(invalid),"Invalid texture settings accepted");}
        const TextureInfo info{3,2,STRATUM_TEXTURE_LINEAR_RGBA8,settings};
        auto v3=texture_settings_header(info);require(v3.size()==48,"Texture v3 header size");
        v3.resize(48+info.bytes(),17);
        const auto parse=[](const std::vector<uint8_t>& data){std::istringstream in(std::string(reinterpret_cast<const char*>(data.data()),data.size()),std::ios::binary|std::ios::in);return read_header(in,data.size());};
        const auto decoded=parse(v3);require(decoded.width==3&&decoded.height==2&&decoded.format==2&&settings_words(decoded.settings)==settings_words(settings),"Texture v3 settings round trip");
        const auto rejected=[&](const std::vector<uint8_t>& data){try{(void)parse(data);return false;}catch(const std::invalid_argument&){return true;}};
        auto corrupt=v3;corrupt[24]=9;require(rejected(corrupt),"Invalid v3 sampler must be rejected");
        corrupt=v3;corrupt[8]=0;require(rejected(corrupt),"Invalid width rejected");
        corrupt=v3;corrupt.pop_back();require(rejected(corrupt),"Truncated payload rejected");
        corrupt=v3;corrupt.resize(47);require(rejected(corrupt),"Truncated settings header rejected");
        const auto v2header=texture_header(info);std::vector<uint8_t> v2(v2header.begin(),v2header.end());v2.resize(20+info.bytes(),17);
        require(settings_words(parse(v2).settings)==settings_words(default_texture_settings),"Texture v2 compatibility");
        std::vector<uint8_t> v1(8+STRATUM_TEXTURE_BYTES,255);std::copy_n("STRTEX01",8,v1.begin());require(parse(v1).width==256&&settings_words(parse(v1).settings)==settings_words(default_texture_settings),"Texture v1 compatibility");
        std::cout << "PASS v1/v2/v3 container header and corruption checks\n";
        std::cout << "PASS texture settings, mip counts, memory estimate and aspect-preserving resize\n";
        std::cout << "PASS all 65536 BGRA pixels, bottom-up RGBA, opaque alpha, invalid sizes\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
