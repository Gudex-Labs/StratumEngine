#ifndef STRATUM_TEXTURE_ASSET_H
#define STRATUM_TEXTURE_ASSET_H
#include <stratum/core/abi.h>
#define STRATUM_TEXTURE_ASSET_ID "stratum.assets.texture"
#define STRATUM_TEXTURE_SIDE 256u
#define STRATUM_TEXTURE_BYTES (STRATUM_TEXTURE_SIDE*STRATUM_TEXTURE_SIDE*4u)
/* Opaque sRGB RGBA, bottom row first. Bytes valid only during reply. */
typedef StratumResult (STRATUM_CALL *StratumTextureReply)(void*,const uint8_t*,uint32_t);
typedef struct StratumTextureAssetFunctions {
    uint64_t (STRATUM_CALL *revision)(void*);
    StratumResult (STRATUM_CALL *get)(void*,const char*,StratumTextureReply,void*);
} StratumTextureAssetFunctions;

#define STRATUM_TEXTURE_IMAGE_VERSION 2u
/* Same reply as v2, with RGBA8 interpreted as data before resizing or uploading. */
#define STRATUM_TEXTURE_DATA_VERSION 3u
/* Original linear HDR pixels, before material texture settings are applied. */
#define STRATUM_TEXTURE_HDRI_VERSION 4u
#define STRATUM_TEXTURE_MAX_SIDE 8192u
enum { STRATUM_TEXTURE_SRGBA8=1, STRATUM_TEXTURE_LINEAR_RGBA8, STRATUM_TEXTURE_LINEAR_RGBA16F };
/* Tightly packed, bottom row first, with straight alpha. Valid during reply. */
typedef struct StratumTextureImage {
    uint32_t width, height, format;
    uint32_t byte_count;
    const uint8_t* pixels;
} StratumTextureImage;
typedef StratumResult (STRATUM_CALL *StratumTextureImageReply)(void*,const StratumTextureImage*);
typedef struct StratumTextureImageFunctions {
    uint64_t (STRATUM_CALL *revision)(void*);
    StratumResult (STRATUM_CALL *get)(void*,const char*,StratumTextureImageReply,void*);
} StratumTextureImageFunctions;
/* Authoring settings are persisted separately from original pixels. */
#define STRATUM_TEXTURE_SETTINGS_ID "stratum.assets.texture_settings"
enum { STRATUM_FILTER_NEAREST=0, STRATUM_FILTER_BILINEAR=1, STRATUM_FILTER_TRILINEAR=2 };
enum { STRATUM_ADDRESS_CLAMP=0, STRATUM_ADDRESS_REPEAT=1, STRATUM_ADDRESS_MIRROR=2 };
typedef struct StratumTextureSettings {
    uint32_t mipmaps, filter, address_u, address_v, max_size, flip_green, anisotropy;
} StratumTextureSettings;
typedef struct StratumTextureSettingsFunctions {
    StratumResult (STRATUM_CALL *get)(void*,const char*,StratumTextureSettings*);
} StratumTextureSettingsFunctions;
#endif
