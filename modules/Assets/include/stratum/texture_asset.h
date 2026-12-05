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
#endif
