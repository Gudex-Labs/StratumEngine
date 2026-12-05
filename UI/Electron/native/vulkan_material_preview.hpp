#pragma once
#include "preview_device.hpp"
#include <stratum/core/module_manager.hpp>
namespace stratum::editor {
class VulkanMaterialPreview {
    std::unique_ptr<vkpreview::Gallery> scene_;
    std::unique_ptr<vkpreview::gpu::Preview> gpu_;
public:
    static constexpr uint32_t side=384;
    nlohmann::json graphStats()const{return gpu_?gpu_->graphStats():nlohmann::json{{"live",0},{"compiled",0},{"hits",0},{"evictions",0},{"draws",0},{"failures",0},{"pipelineBuilds",0}};}
    void reset() noexcept {gpu_.reset();scene_.reset();}
    std::vector<uint8_t> render(ModuleManager& manager,uint32_t primitive,uint32_t preset,const std::array<float,4>& tint,const char* texture,const StratumDemoMaterialView* view,std::string_view graph={}){
        // Validate/collect with the real RenderDemo before allocating GPU resources.
        try {
            if(!scene_){auto scene=std::make_unique<vkpreview::Gallery>();scene->attach([&manager](const char* id,uint32_t version,StratumService& out){return manager.query(id,version,out);});scene_=std::move(scene);}
            auto batch=!graph.empty()?scene_->graphView(primitive,preset,tint,view,texture,graph):view?scene_->materialView(primitive,preset,tint,*view,texture):scene_->materialPreview(primitive,preset,tint,texture);
            if(!gpu_){auto gpu=std::make_unique<vkpreview::gpu::Preview>(nullptr,false,GetEnvironmentVariableW(L"STRATUM_VULKAN_VALIDATION",nullptr,0)>0);gpu->initMaterial();gpu_=std::move(gpu);}
            return gpu_->materialFrame(std::move(batch),side);
        }catch(...){reset();throw;}
    }
};
}
