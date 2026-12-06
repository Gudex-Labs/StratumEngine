#pragma once
#include "preview_device.hpp"
#include <stratum/core/module_manager.hpp>
namespace stratum::editor {
class VulkanMaterialPreview {
    std::unique_ptr<vkpreview::Gallery> scene_;
    std::unique_ptr<vkpreview::gpu::Preview> gpu_,mxGpu_;
    std::string environmentTexture_;
    StratumMxEnvironment environment_=mxenv::defaults;
public:
    static constexpr uint32_t side=384;
    void reset() noexcept {mxGpu_.reset();gpu_.reset();scene_.reset();}
    void setEnvironment(const std::string& texture,float intensity,float yaw,uint32_t samples){
        environmentTexture_=texture;
        environment_.intensity=intensity;environment_.yaw_degrees=yaw;environment_.samples=samples;
    }
    std::vector<uint8_t> render(ModuleManager& manager,uint32_t primitive,uint32_t preset,const std::array<float,4>& tint,const char* texture,const StratumDemoMaterialView* view){
        // Validate/collect with the real RenderDemo before allocating GPU resources.
        try {
            if(!scene_){auto scene=std::make_unique<vkpreview::Gallery>();scene->attach([&manager](const char* id,uint32_t version,StratumService& out){return manager.query(id,version,out);});scene_=std::move(scene);}
            auto batch=view?scene_->materialView(primitive,preset,tint,*view,texture):scene_->materialPreview(primitive,preset,tint,texture);
            mxGpu_.reset();
            if(!gpu_){auto gpu=std::make_unique<vkpreview::gpu::Preview>(nullptr,false,GetEnvironmentVariableW(L"STRATUM_VULKAN_VALIDATION",nullptr,0)>0);gpu->initMaterial();gpu_=std::move(gpu);}
            return gpu_->materialFrame(std::move(batch),side);
        }catch(...){reset();throw;}
    }
    std::vector<uint8_t> renderMaterialX(ModuleManager& manager,uint32_t primitive,const nlohmann::json& report,const StratumDemoMaterialView* view,uint32_t& compiled,bool stage){
        // Capture native geometry and resource IDs via the already accepted RenderDemo path.
        // A CPU capture is not a shader execution; compiled is set only by the actual Vulkan pipeline.
        if(!scene_){auto scene=std::make_unique<vkpreview::Gallery>();scene->attach([&manager](const char* id,uint32_t version,StratumService& out){return manager.query(id,version,out);});scene_=std::move(scene);}
        scene_->setEnvironment(environmentTexture_,environment_.intensity,environment_.yaw_degrees,environment_.samples);
        const auto captured=scene_->materialXPreview(primitive,report.dump(),view);
        try{
            gpu_.reset(); // At most one extra Vulkan preview device.
            if(!mxGpu_){auto gpu=std::make_unique<vkpreview::gpu::Preview>(nullptr,false,GetEnvironmentVariableW(L"STRATUM_VULKAN_VALIDATION",nullptr,0)>0);gpu->initMaterial();mxGpu_=std::move(gpu);}
            return mxGpu_->materialXFrame(report,captured,side,compiled,stage,primitive==STRATUM_WORLD_PLANE);
        }catch(...){mxGpu_.reset();throw;}
    }
};
}
