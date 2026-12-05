#pragma once
#include "device.hpp"
#include <stratum/graphics.h>
#include <stratum/core/module_sdk.hpp>
#include <cstring>

namespace stratum::render {
// Only this adapter knows the concrete OpenGL Device. No C++ vtable crosses DLLs.
template<auto Method> struct GraphicsCall;
template<class... Args,StratumResult(Device::*Method)(Args...)>
struct GraphicsCall<Method> {
    static StratumResult STRATUM_CALL run(void* ptr,Args... args) noexcept {
        if(!ptr)return STRATUM_INVALID;
        auto& self=*static_cast<Device*>(ptr);
        if(!self.ready())return STRATUM_WRONG_STATE;
        return sdk::guard(self.host(),[&]() -> StratumResult {
            try{return (self.*Method)(args...);}
            catch(const std::invalid_argument& e){sdk::log(self.host(),STRATUM_ERROR,e.what());return STRATUM_INVALID;}
        });
    }
};
inline StratumResult STRATUM_CALL builtin_program(void* ptr,uint32_t kind,StratumRenderHandle* out) noexcept {
    if(!out||kind!=STRATUM_BUILTIN_WORLD_ALBEDO)return STRATUM_INVALID;
    return GraphicsCall<&Device::program>::run(ptr,"scene.vert","preview_material.frag",out);
}
inline StratumResult STRATUM_CALL capabilities(void* ptr,StratumGraphicsCaps* out) noexcept {
    if(!out||out->size!=sizeof(*out))return STRATUM_INVALID;
    StratumGpuInfo info{};info.size=sizeof(info);
    const auto status=GraphicsCall<&Device::info>::run(ptr,&info);
    if(status!=STRATUM_OK)return status;
    *out={};out->size=sizeof(*out);out->api=STRATUM_GRAPHICS_OPENGL;
    out->major=info.gl_major;out->minor=info.gl_minor;
    out->features=STRATUM_GRAPHICS_HDR|STRATUM_GRAPHICS_FXAA|STRATUM_GRAPHICS_SHADOWS|
        STRATUM_GRAPHICS_GRID|STRATUM_GRAPHICS_TIMESTAMPS|STRATUM_GRAPHICS_READBACK;
    out->max_texture=info.max_texture;out->max_samples=info.max_samples;
    std::memcpy(out->vendor,info.vendor,sizeof(out->vendor));
    std::memcpy(out->adapter,info.renderer,sizeof(out->adapter));
    std::memcpy(out->version,info.version,sizeof(out->version));
    return STRATUM_OK;
}
inline StratumResult STRATUM_CALL graphics_stats(void* ptr,StratumGraphicsStats* out) noexcept {
    if(!out||out->size!=sizeof(*out))return STRATUM_INVALID;
    StratumRenderStats s{};s.size=sizeof(s);
    const auto status=GraphicsCall<&Device::stats>::run(ptr,&s);
    if(status!=STRATUM_OK)return status;
    *out={sizeof(*out),s.draws,s.triangles,s.lines,s.buffers,s.meshes,s.textures,s.programs,s.targets,s.queries,
        s.storage_bytes,s.submitted_frames,s.gpu_dropped,s.gl_errors,s.debug_high};
    return STRATUM_OK;
}
inline constexpr StratumGraphicsFunctions graphics_functions{
    GraphicsCall<&Device::buffer>::run,GraphicsCall<&Device::update>::run,
    GraphicsCall<&Device::mesh>::run,GraphicsCall<&Device::texture>::run,builtin_program,
    GraphicsCall<&Device::target>::run,GraphicsCall<&Device::resize>::run,GraphicsCall<&Device::destroy>::run,
    GraphicsCall<&Device::pipeline_configure>::run,GraphicsCall<&Device::pipeline_info>::run,
    GraphicsCall<&Device::lighting_configure>::run,GraphicsCall<&Device::lighting_prepare>::run,
    GraphicsCall<&Device::lighting_info>::run,GraphicsCall<&Device::begin>::run,GraphicsCall<&Device::draw>::run,
    GraphicsCall<&Device::editor_grid>::run,GraphicsCall<&Device::end>::run,GraphicsCall<&Device::read>::run,
    capabilities,graphics_stats,GraphicsCall<&Device::gpu_time>::run};
}
