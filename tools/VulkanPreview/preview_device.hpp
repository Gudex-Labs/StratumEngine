#pragma once
#include <windows.h>
#include <vulkan/vulkan.h>
#include "editor_window.hpp"
#include "image_policy.hpp"
#include "lighting_policy.hpp"
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string_view>
#include <vector>
#include <array>
#include <utility>
#include <string>
#ifdef STRATUM_VULKAN_EDITOR
#include "materialx_vk_bindings.hpp"
#endif

namespace stratum::vkpreview::gpu {
using namespace stratum::vkpreview;
template<class T>T vkinfo(VkStructureType type){T v{};v.sType=type;return v;}
inline void require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
inline void vkcheck(VkResult r,const char* op){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(op)+": VkResult "+std::to_string(r));}
#define VK(call) vkcheck((call),#call)
inline bool supportedFormat(VkSurfaceFormatKHR f){return f.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR&&(f.format==VK_FORMAT_B8G8R8A8_SRGB||f.format==VK_FORMAT_R8G8B8A8_SRGB||f.format==VK_FORMAT_B8G8R8A8_UNORM||f.format==VK_FORMAT_R8G8B8A8_UNORM||f.format==VK_FORMAT_UNDEFINED);}
inline bool srgb(VkFormat f){return f==VK_FORMAT_B8G8R8A8_SRGB||f==VK_FORMAT_R8G8B8A8_SRGB;}
constexpr uint64_t timeoutNs=10'000'000'000ull;
struct Buffer {VkBuffer handle{};VkDeviceMemory memory{};VkDeviceSize bytes{};};
struct SurfaceImage {VkImage image{};VkImageView view{};VkFramebuffer framebuffer{};VkSemaphore finished{};};
inline std::filesystem::path shaderDir(){
    std::wstring name(32768,L'\0');const auto len=GetModuleFileNameW(nullptr,name.data(),static_cast<DWORD>(name.size()));
    require(len>0&&len<name.size(),"GetModuleFileNameW failed");name.resize(len);
    return std::filesystem::path(name).parent_path()/"assets"/"vulkan-preview";
}
inline std::vector<uint32_t> readSpirv(const std::filesystem::path& path){
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    require(bool(file),"Cannot open SPIR-V shader; rebuild StratumVulkanPreviewShaders");
    const auto size=file.tellg();require(size>0&&size<=1024*1024&&static_cast<std::streamoff>(size)%4==0,"Invalid SPIR-V size");
    std::vector<uint32_t> words(static_cast<size_t>(size)/4);file.seekg(0);
    require(bool(file.read(reinterpret_cast<char*>(words.data()),static_cast<std::streamsize>(size))),"Cannot read SPIR-V");
    require(words[0]==0x07230203u,"Invalid SPIR-V magic");return words;
}
class Preview {
    HWND window_{}; bool test_,validation_;
    bool offscreenMaterial_=false;
    VkInstance instance_{};VkDebugUtilsMessengerEXT messenger_{};VkSurfaceKHR surface_{};
    VkPhysicalDevice physical_{};VkPhysicalDeviceProperties properties_{};VkDevice device_{};
    uint32_t family_{};VkQueue queue_{};
    VkCommandPool pool_{};VkCommandBuffer cmd_{};VkFence fence_{};VkSemaphore available_{};
    VkSwapchainKHR swapchain_{};VkExtent2D extent_{},sceneExtent_{},requestedExtent_{},client_{};VkFormat colorFormat_{},depthFormat_{};
    std::vector<SurfaceImage> images_;
    VkImage depth_{};VkDeviceMemory depthMemory_{};VkImageView depthView_{};
    VkRenderPass pass_{};VkPipelineLayout layout_{};VkPipeline pipeline_{};VkShaderModule vert_{},frag_{};
    Buffer vertices_,indices_,pixels_;uint32_t indexCount_{};
    std::unique_ptr<Gallery> gallery_;std::unique_ptr<EditorSession> editor_;Batch batch_;
    Buffer overlayBuffer_;VkPipeline overlayPipeline_{};
    bool externalScene_=false,externalOrtho_=false,wire_=false,sourceLighting_=true,vsync_=true;
    unsigned externalPlane_=0;float externalGridStep_=1.f;
    uint32_t externalOverlayCount_=0;VkPresentModeKHR presentMode_=VK_PRESENT_MODE_FIFO_KHR;

    std::chrono::steady_clock::time_point editorTick_=std::chrono::steady_clock::now(),editorFpsStart_=editorTick_;
    bool samplerAnisotropy_=false;
    unsigned editorFps_=0,editorFpsFrames_=0;bool lab_=false,textured_=true;
    VkDescriptorSetLayout descriptorLayout_{};VkDescriptorPool descriptorPool_{};VkDescriptorSet descriptor_{};
    struct Target{VkImage image{};VkDeviceMemory memory{};VkImageView view{};};
    struct SampledImage {Target target;VkSampler sampler{};VkDeviceSize bytes{};};
    std::map<std::shared_ptr<const TextureImage>,SampledImage> sampledImages_;
    std::map<TextureSlots,VkDescriptorSet> materialSets_;
    VkDescriptorSetLayout materialLayout_{};
    VkDescriptorPool materialPool_{};
    Target hdr_,multisample_,shadow_,materialColor_;
    std::array<VkImageView,3> shadowViews_{};std::array<VkFramebuffer,3> shadowFrames_{};
    VkRenderPass shadowPass_{};VkPipeline shadowPipeline_{},skyPipeline_{},gridPipeline_{};VkPipelineLayout shadowLayout_{};
    VkSampler shadowSampler_{};VkFormat shadowFormat_{};Buffer lightingBuffer_;
    unsigned shadowSize_=0;bool sky_=false,grid_=false;
    VkQueryPool timestamps_{};unsigned timestampBits_=0;bool timestampPending_=false;double gpuMs_=0;
    unsigned lastShadowDraws_=0;

    VkFramebuffer sceneFramebuffer_{};
    VkRenderPass postPass_{}; VkPipeline postPipeline_{};VkPipelineLayout postLayout_{};
    VkDescriptorSetLayout postDescriptorLayout_{};VkDescriptorPool postPool_{};VkDescriptorSet postSet_{};VkSampler postSampler_{};
    VkShaderModule postVert_{},postFrag_{};
    VkSampleCountFlagBits samples_=VK_SAMPLE_COUNT_1_BIT;
    unsigned aa_=0;float exposure_=0;
    static constexpr VkFormat hdrFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
    uint64_t pixelHash_{};unsigned centerGreen_{};std::vector<uint8_t> diagnosticPixels_,lightingBaseline_;
    std::atomic_uint errors_{0};bool dirty_{true};uint32_t generations_{},presented_{};
#ifdef STRATUM_VULKAN_EDITOR
#include "materialx_vk_preview.inc"
#endif
    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT,const VkDebugUtilsMessengerCallbackDataEXT* data,void* user){
        auto& self=*static_cast<Preview*>(user);
        if(severity&VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)++self.errors_;
        std::cerr<<"Vulkan validation: "<<(data&&data->pMessage?data->pMessage:"")<<'\n';return VK_FALSE;
    }
    VkDebugUtilsMessengerCreateInfoEXT debugInfo(){
        auto d=vkinfo<VkDebugUtilsMessengerCreateInfoEXT>(VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT);
        d.messageSeverity=VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        d.messageType=VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT|VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        d.pfnUserCallback=debugCallback;d.pUserData=this;return d;
    }
    void instance(){
        uint32_t version=VK_API_VERSION_1_0;
        auto getVersion=reinterpret_cast<PFN_vkEnumerateInstanceVersion>(vkGetInstanceProcAddr(nullptr,"vkEnumerateInstanceVersion"));
        if(getVersion) VK(getVersion(&version));require(version>=VK_API_VERSION_1_1,"Vulkan 1.1 loader required");
        std::vector<const char*> extensions;
        if(!offscreenMaterial_)extensions={VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        const char* layer="VK_LAYER_KHRONOS_validation";
        if(validation_){
            uint32_t count=0;VK(vkEnumerateInstanceLayerProperties(&count,nullptr));std::vector<VkLayerProperties> list(count);
            VK(vkEnumerateInstanceLayerProperties(&count,list.data()));
            require(std::any_of(list.begin(),list.end(),[&](const auto& x){return std::strcmp(x.layerName,layer)==0;}),"Khronos validation layer missing; install Vulkan SDK validation layers");
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        auto app=vkinfo<VkApplicationInfo>(VK_STRUCTURE_TYPE_APPLICATION_INFO);app.pApplicationName="Stratum Vulkan Preview";app.applicationVersion=1;app.pEngineName="Stratum";app.apiVersion=VK_API_VERSION_1_1;
        auto ci=vkinfo<VkInstanceCreateInfo>(VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);ci.pApplicationInfo=&app;ci.enabledExtensionCount=static_cast<uint32_t>(extensions.size());ci.ppEnabledExtensionNames=extensions.data();
        auto debug=debugInfo();if(validation_){ci.enabledLayerCount=1;ci.ppEnabledLayerNames=&layer;ci.pNext=&debug;}
        VK(vkCreateInstance(&ci,nullptr,&instance_));
        if(validation_){auto create=reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance_,"vkCreateDebugUtilsMessengerEXT"));require(create!=nullptr,"Debug utils missing");VK(create(instance_,&debug,nullptr,&messenger_));}
        if(!offscreenMaterial_){auto surface=vkinfo<VkWin32SurfaceCreateInfoKHR>(VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR);surface.hinstance=GetModuleHandleW(nullptr);surface.hwnd=window_;VK(vkCreateWin32SurfaceKHR(instance_,&surface,nullptr,&surface_));}
    }
    void selectDevice(){
        uint32_t count=0;VK(vkEnumeratePhysicalDevices(instance_,&count,nullptr));require(count>0,"No Vulkan physical devices; update GPU driver");
        std::vector<VkPhysicalDevice> devices(count);VK(vkEnumeratePhysicalDevices(instance_,&count,devices.data()));int best=-1;
        for(auto p:devices){
            VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(p,&props);if(props.apiVersion<VK_API_VERSION_1_1)continue;
            uint32_t n=0;
            if(!offscreenMaterial_){VK(vkEnumerateDeviceExtensionProperties(p,nullptr,&n,nullptr));std::vector<VkExtensionProperties> ex(n);VK(vkEnumerateDeviceExtensionProperties(p,nullptr,&n,ex.data()));
            if(!std::any_of(ex.begin(),ex.end(),[](const auto& e){return std::strcmp(e.extensionName,VK_KHR_SWAPCHAIN_EXTENSION_NAME)==0;}))continue;
            VkSurfaceCapabilitiesKHR caps{};VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(p,surface_,&caps));
            if(!(caps.supportedUsageFlags&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)||(test_&&!(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)))continue;
            n=0;VK(vkGetPhysicalDeviceSurfaceFormatsKHR(p,surface_,&n,nullptr));std::vector<VkSurfaceFormatKHR> formats(n);VK(vkGetPhysicalDeviceSurfaceFormatsKHR(p,surface_,&n,formats.data()));
            if(!std::any_of(formats.begin(),formats.end(),supportedFormat))continue;}
            else { VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(p,VK_FORMAT_R8G8B8A8_SRGB,&fp);constexpr auto needed=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;if((fp.optimalTilingFeatures&needed)!=needed)continue; }
            VkFormat depth=VK_FORMAT_UNDEFINED;
            for(auto f:{VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM}){VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(p,f,&fp);if(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT){depth=f;break;}}
            if(depth==VK_FORMAT_UNDEFINED)continue;
            n=0;vkGetPhysicalDeviceQueueFamilyProperties(p,&n,nullptr);std::vector<VkQueueFamilyProperties> families(n);vkGetPhysicalDeviceQueueFamilyProperties(p,&n,families.data());
            for(uint32_t i=0;i<n;++i){VkBool32 present=VK_TRUE;if(!offscreenMaterial_)VK(vkGetPhysicalDeviceSurfaceSupportKHR(p,i,surface_,&present));if(!present||!families[i].queueCount||!(families[i].queueFlags&VK_QUEUE_GRAPHICS_BIT))continue;
                const int score=props.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?100:props.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU?50:10;
                if(score>best){best=score;physical_=p;properties_=props;family_=i;depthFormat_=depth;timestampBits_=families[i].timestampValidBits;}break;}
        }
        require(physical_!=VK_NULL_HANDLE,"No Vulkan 1.1 adapter with graphics+present queue, sRGB swapchain, depth and required usage");
        std::cout<<"Vulkan adapter: "<<properties_.deviceName<<" | API "<<VK_VERSION_MAJOR(properties_.apiVersion)<<'.'<<VK_VERSION_MINOR(properties_.apiVersion)<<" | queue "<<family_<<'\n';
        float priority=1;auto q=vkinfo<VkDeviceQueueCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);q.queueFamilyIndex=family_;q.queueCount=1;q.pQueuePriorities=&priority;
        const char* extension=VK_KHR_SWAPCHAIN_EXTENSION_NAME;auto d=vkinfo<VkDeviceCreateInfo>(VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);d.queueCreateInfoCount=1;d.pQueueCreateInfos=&q;d.enabledExtensionCount=offscreenMaterial_?0u:1u;d.ppEnabledExtensionNames=offscreenMaterial_?nullptr:&extension;
        VkPhysicalDeviceFeatures availableFeatures{},enabledFeatures{};vkGetPhysicalDeviceFeatures(physical_,&availableFeatures);
        enabledFeatures.samplerAnisotropy=availableFeatures.samplerAnisotropy;samplerAnisotropy_=enabledFeatures.samplerAnisotropy!=0;d.pEnabledFeatures=&enabledFeatures;
        VK(vkCreateDevice(physical_,&d,nullptr,&device_));vkGetDeviceQueue(device_,family_,0,&queue_);
        auto p=vkinfo<VkCommandPoolCreateInfo>(VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO);p.queueFamilyIndex=family_;VK(vkCreateCommandPool(device_,&p,nullptr,&pool_));
        auto c=vkinfo<VkCommandBufferAllocateInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO);c.commandPool=pool_;c.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;c.commandBufferCount=1;VK(vkAllocateCommandBuffers(device_,&c,&cmd_));
        auto fence=vkinfo<VkFenceCreateInfo>(VK_STRUCTURE_TYPE_FENCE_CREATE_INFO);fence.flags=VK_FENCE_CREATE_SIGNALED_BIT;VK(vkCreateFence(device_,&fence,nullptr,&fence_));
        auto sem=vkinfo<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);VK(vkCreateSemaphore(device_,&sem,nullptr,&available_));
        if(timestampBits_){auto qp=vkinfo<VkQueryPoolCreateInfo>(VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO);qp.queryType=VK_QUERY_TYPE_TIMESTAMP;qp.queryCount=2;VK(vkCreateQueryPool(device_,&qp,nullptr,&timestamps_));}
        for(auto f:{VK_FORMAT_D32_SFLOAT,VK_FORMAT_D16_UNORM}){VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(physical_,f,&fp);if((fp.optimalTilingFeatures&(VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))==(VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)){shadowFormat_=f;break;}}
        require(shadowFormat_!=VK_FORMAT_UNDEFINED,"No sampled depth attachment format for CSM");

    }
    uint32_t memoryType(uint32_t bits,VkMemoryPropertyFlags flags){VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties(physical_,&props);
        for(uint32_t i=0;i<props.memoryTypeCount;++i)if((bits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags)return i;
        throw std::runtime_error("Required Vulkan memory type not available");}
    void createBuffer(Buffer& b,VkDeviceSize bytes,VkBufferUsageFlags usage,const void* data=nullptr,VkMemoryPropertyFlags flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT){
        b.bytes=bytes;auto ci=vkinfo<VkBufferCreateInfo>(VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO);ci.size=bytes;ci.usage=usage;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;VK(vkCreateBuffer(device_,&ci,nullptr,&b.handle));
        VkMemoryRequirements r{};vkGetBufferMemoryRequirements(device_,b.handle,&r);auto a=vkinfo<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);a.allocationSize=r.size;a.memoryTypeIndex=memoryType(r.memoryTypeBits,flags);
        VK(vkAllocateMemory(device_,&a,nullptr,&b.memory));VK(vkBindBufferMemory(device_,b.handle,b.memory,0));
        if(data){void* map=nullptr;VK(vkMapMemory(device_,b.memory,0,bytes,0,&map));std::memcpy(map,data,static_cast<size_t>(bytes));vkUnmapMemory(device_,b.memory);}
    }
    void freeBuffer(Buffer& b)noexcept{if(b.handle)vkDestroyBuffer(device_,b.handle,nullptr);if(b.memory)vkFreeMemory(device_,b.memory,nullptr);b={};}
    void upload(Buffer& dest,VkDeviceSize bytes,VkBufferUsageFlags usage,VkAccessFlags access,const void* data){
        Buffer staging{};
        try{
            createBuffer(staging,bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,data);
            createBuffer(dest,bytes,usage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,nullptr,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));VK(vkResetCommandPool(device_,pool_,0));
            auto begin=vkinfo<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;VK(vkBeginCommandBuffer(cmd_,&begin));
            VkBufferCopy copy{0,0,bytes};vkCmdCopyBuffer(cmd_,staging.handle,dest.handle,1,&copy);
            auto b=vkinfo<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=access;b.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=dest.handle;b.size=bytes;
            vkCmdPipelineBarrier(cmd_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,0,0,nullptr,1,&b,0,nullptr);VK(vkEndCommandBuffer(cmd_));VK(vkResetFences(device_,1,&fence_));
            auto sub=vkinfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);sub.commandBufferCount=1;sub.pCommandBuffers=&cmd_;VK(vkQueueSubmit(queue_,1,&sub,fence_));VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));VK(vkResetCommandPool(device_,pool_,0));
            freeBuffer(staging);
        }catch(...){(void)vkDeviceWaitIdle(device_);if(pool_)(void)vkResetCommandPool(device_,pool_,0);freeBuffer(staging);throw;}
    }
    void freeSampledImage(SampledImage& image) noexcept {
        if(image.sampler)vkDestroySampler(device_,image.sampler,nullptr);
        freeTarget(image.target);
        image={};
    }
    void freeMaterialSets() noexcept {
        if(materialPool_)vkDestroyDescriptorPool(device_,materialPool_,nullptr);
        materialPool_=VK_NULL_HANDLE;
        materialSets_.clear();
    }
    void freeMaterialResources() noexcept {
        freeMaterialSets();
        for(auto& [source,image]:sampledImages_)freeSampledImage(image);
        sampledImages_.clear();
        if(materialLayout_)vkDestroyDescriptorSetLayout(device_,materialLayout_,nullptr);
        if(descriptorPool_)vkDestroyDescriptorPool(device_,descriptorPool_,nullptr);
        if(descriptorLayout_)vkDestroyDescriptorSetLayout(device_,descriptorLayout_,nullptr);
        freeBuffer(lightingBuffer_);
    }
    void uploadImage(SampledImage& image,const TextureImage& source){
        const VkFormat format=source.format==STRATUM_RGBA16F?VK_FORMAT_R16G16B16A16_SFLOAT:
            source.format==STRATUM_SRGBA8?VK_FORMAT_R8G8B8A8_SRGB:VK_FORMAT_R8G8B8A8_UNORM;
        VkFormatProperties features{};
        vkGetPhysicalDeviceFormatProperties(physical_,format,&features);
        const auto supported=features.optimalTilingFeatures;
        const auto required=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        require((supported&required)==required,"Sampled texture format unavailable");
        const bool filterable=(supported&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)!=0;
        const auto canBlit=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT;
        const bool generate=source.mipmaps&&filterable&&(supported&canBlit)==canBlit;
        const uint32_t levels=generate?mipLevels(source.width,source.height):1;
        auto desc=vkinfo<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);
        desc.imageType=VK_IMAGE_TYPE_2D;
        desc.format=format;
        desc.extent={source.width,source.height,1};
        desc.mipLevels=levels;
        desc.arrayLayers=1;
        desc.samples=VK_SAMPLE_COUNT_1_BIT;
        desc.tiling=VK_IMAGE_TILING_OPTIMAL;
        desc.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        if(levels>1)desc.usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VkImageFormatProperties limits{};
        VK(vkGetPhysicalDeviceImageFormatProperties(physical_,format,desc.imageType,desc.tiling,desc.usage,0,&limits));
        require(source.width<=limits.maxExtent.width&&source.height<=limits.maxExtent.height&&
            levels<=limits.maxMipLevels,"Texture exceeds Vulkan device limits");
        Buffer staging{};
        try{
            auto& target=image.target;
            VK(vkCreateImage(device_,&desc,nullptr,&target.image));
            VkMemoryRequirements requirements{};
            vkGetImageMemoryRequirements(device_,target.image,&requirements);
            auto allocation=vkinfo<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);
            allocation.allocationSize=requirements.size;
            allocation.memoryTypeIndex=memoryType(requirements.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            VK(vkAllocateMemory(device_,&allocation,nullptr,&target.memory));
            VK(vkBindImageMemory(device_,target.image,target.memory,0));
            image.bytes=requirements.size;
            auto view=vkinfo<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);
            view.image=target.image;
            view.viewType=VK_IMAGE_VIEW_TYPE_2D;
            view.format=format;
            view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};
            VK(vkCreateImageView(device_,&view,nullptr,&target.view));
            auto sampler=vkinfo<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);
            sampler.magFilter=sampler.minFilter=source.filter&&filterable?VK_FILTER_LINEAR:VK_FILTER_NEAREST;
            sampler.mipmapMode=source.filter==2&&filterable?VK_SAMPLER_MIPMAP_MODE_LINEAR:VK_SAMPLER_MIPMAP_MODE_NEAREST;
            const auto wrap=[](uint32_t mode){return mode==2?VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT:mode==1?VK_SAMPLER_ADDRESS_MODE_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;};
            sampler.addressModeU=wrap(source.addressU);sampler.addressModeV=wrap(source.addressV);sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampler.anisotropyEnable=samplerAnisotropy_&&source.anisotropy>1&&source.filter&&filterable;
            sampler.maxAnisotropy=sampler.anisotropyEnable?std::min(float(source.anisotropy),properties_.limits.maxSamplerAnisotropy):1.f;
            sampler.maxLod=float(levels-1);
            VK(vkCreateSampler(device_,&sampler,nullptr,&image.sampler));

            createBuffer(staging,source.data.size(),VK_BUFFER_USAGE_TRANSFER_SRC_BIT,source.data.data());
            VK(vkResetCommandPool(device_,pool_,0));
            auto begin=vkinfo<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);
            begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            VK(vkBeginCommandBuffer(cmd_,&begin));

            auto transition=[&](uint32_t first,uint32_t count,VkImageLayout from,VkImageLayout to,
                VkAccessFlags produced,VkAccessFlags consumed,VkPipelineStageFlags before,VkPipelineStageFlags after){
                auto barrier=vkinfo<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);
                barrier.image=target.image;
                barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,first,count,0,1};
                barrier.oldLayout=from;
                barrier.newLayout=to;
                barrier.srcAccessMask=produced;
                barrier.dstAccessMask=consumed;
                barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
                vkCmdPipelineBarrier(cmd_,before,after,0,0,nullptr,0,nullptr,1,&barrier);
            };
            constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
            constexpr auto fragment=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            constexpr auto dst=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            constexpr auto src=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            constexpr auto readable=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            transition(0,levels,VK_IMAGE_LAYOUT_UNDEFINED,dst,0,VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,transfer);
            VkBufferImageCopy copy{};
            copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
            copy.imageExtent=desc.extent;
            vkCmdCopyBufferToImage(cmd_,staging.handle,target.image,dst,1,&copy);
            for(uint32_t level=1;level<levels;++level){
                transition(level-1,1,dst,src,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,transfer,transfer);
                VkImageBlit blit{};
                blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level-1,0,1};
                blit.srcOffsets[1]={int32_t(mipSide(source.width,level-1)),int32_t(mipSide(source.height,level-1)),1};
                blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level,0,1};
                blit.dstOffsets[1]={int32_t(mipSide(source.width,level)),int32_t(mipSide(source.height,level)),1};
                vkCmdBlitImage(cmd_,target.image,src,target.image,dst,1,&blit,VK_FILTER_LINEAR);
            }
            if(levels>1)transition(0,levels-1,src,readable,VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,transfer,fragment);
            transition(levels-1,1,dst,readable,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,transfer,fragment);
            VK(vkEndCommandBuffer(cmd_));
            VK(vkResetFences(device_,1,&fence_));
            auto submit=vkinfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);
            submit.commandBufferCount=1;
            submit.pCommandBuffers=&cmd_;
            VK(vkQueueSubmit(queue_,1,&submit,fence_));
            VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));
            freeBuffer(staging);
        }catch(...){
            (void)vkDeviceWaitIdle(device_);
            (void)vkResetCommandPool(device_,pool_,0);
            freeBuffer(staging);
            freeSampledImage(image);
            throw;
        }
    }
    // Called after the previous frame fence, before recording new commands.
    void refreshMaterialSets(const Batch& next,bool imagesChanged){
        std::map<TextureSlots,VkDescriptorSet> sets{{TextureSlots{},VK_NULL_HANDLE}};
        for(const auto& range:next.ranges)sets.try_emplace(range.textures,VK_NULL_HANDLE);
        if(!imagesChanged&&sets.size()==materialSets_.size()&&
            std::equal(sets.begin(),sets.end(),materialSets_.begin(),
                [](const auto& a,const auto& b){return a.first==b.first;}))return;

        VK(vkResetCommandPool(device_,pool_,0));
        freeMaterialSets();
        const std::set used(next.textures.begin(),next.textures.end());
        for(auto it=sampledImages_.begin();it!=sampledImages_.end();){
            if(used.contains(it->first)){++it;continue;}
            freeSampledImage(it->second);
            it=sampledImages_.erase(it);
        }
        for(const auto& source:used){
            auto [it,inserted]=sampledImages_.try_emplace(source);
            if(inserted){
                try{uploadImage(it->second,*source);}
                catch(...){sampledImages_.erase(it);throw;}
            }
        }
        const auto count=static_cast<uint32_t>(sets.size());
        constexpr uint32_t slots=std::tuple_size_v<TextureSlots>;
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,count*slots};
        auto pool=vkinfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        pool.maxSets=count;
        pool.poolSizeCount=1;
        pool.pPoolSizes=&size;
        VK(vkCreateDescriptorPool(device_,&pool,nullptr,&materialPool_));
        auto allocate=vkinfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        allocate.descriptorPool=materialPool_;
        allocate.descriptorSetCount=1;
        allocate.pSetLayouts=&materialLayout_;
        for(auto& [key,set]:sets){
            VK(vkAllocateDescriptorSets(device_,&allocate,&set));
            std::array<VkDescriptorImageInfo,slots> descriptors{};
            for(uint32_t slot=0;slot<slots;++slot){
                const auto& image=sampledImages_.at(next.textures.at(key[slot]));
                descriptors[slot]={image.sampler,image.target.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            }
            auto write=vkinfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
            write.dstSet=set;
            write.descriptorCount=slots;
            write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo=descriptors.data();
            vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
        }
        materialSets_=std::move(sets);
    }
    void createMaterialResources(){
        createBuffer(lightingBuffer_,sizeof(LightingUniform),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        std::array<VkDescriptorSetLayoutBinding,2> bindings{{
            {1,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}}};
        auto layout=vkinfo<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);
        layout.bindingCount=static_cast<uint32_t>(bindings.size());
        layout.pBindings=bindings.data();
        VK(vkCreateDescriptorSetLayout(device_,&layout,nullptr,&descriptorLayout_));
        VkDescriptorSetLayoutBinding textures{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            std::tuple_size_v<TextureSlots>,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        layout.bindingCount=1;
        layout.pBindings=&textures;
        VK(vkCreateDescriptorSetLayout(device_,&layout,nullptr,&materialLayout_));

        std::array<VkDescriptorPoolSize,2> sizes{{
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1}}};
        auto pool=vkinfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);
        pool.maxSets=1;
        pool.poolSizeCount=static_cast<uint32_t>(sizes.size());
        pool.pPoolSizes=sizes.data();
        VK(vkCreateDescriptorPool(device_,&pool,nullptr,&descriptorPool_));
        auto allocate=vkinfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);
        allocate.descriptorPool=descriptorPool_;
        allocate.descriptorSetCount=1;
        allocate.pSetLayouts=&descriptorLayout_;
        VK(vkAllocateDescriptorSets(device_,&allocate,&descriptor_));
        VkDescriptorBufferInfo uniform{lightingBuffer_.handle,0,sizeof(LightingUniform)};
        auto write=vkinfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);
        write.dstSet=descriptor_;
        write.dstBinding=1;
        write.descriptorCount=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo=&uniform;
        vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
        refreshMaterialSets(batch_,true);
    }
    void createShadows(){
        const unsigned side=std::max(shadowSize_,1u);
        auto ci=vkinfo<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);ci.imageType=VK_IMAGE_TYPE_2D;ci.format=shadowFormat_;ci.extent={side,side,1};ci.mipLevels=1;ci.arrayLayers=3;ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        VK(vkCreateImage(device_,&ci,nullptr,&shadow_.image));VkMemoryRequirements r{};vkGetImageMemoryRequirements(device_,shadow_.image,&r);auto alloc=vkinfo<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);alloc.allocationSize=r.size;alloc.memoryTypeIndex=memoryType(r.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device_,&alloc,nullptr,&shadow_.memory));VK(vkBindImageMemory(device_,shadow_.image,shadow_.memory,0));
        auto vi=vkinfo<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);vi.image=shadow_.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;vi.format=shadowFormat_;vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,3};VK(vkCreateImageView(device_,&vi,nullptr,&shadow_.view));
        VkAttachmentDescription a{};a.format=shadowFormat_;a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        VkAttachmentReference depth{0,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.pDepthStencilAttachment=&depth;
        std::array<VkSubpassDependency,2> deps{};deps[0].srcSubpass=VK_SUBPASS_EXTERNAL;deps[0].dstSubpass=0;deps[0].srcStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;deps[0].srcAccessMask=VK_ACCESS_SHADER_READ_BIT;deps[0].dstStageMask=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;deps[0].dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].srcSubpass=0;deps[1].dstSubpass=VK_SUBPASS_EXTERNAL;deps[1].srcStageMask=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;deps[1].srcAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;deps[1].dstStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;deps[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        auto rp=vkinfo<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);rp.attachmentCount=1;rp.pAttachments=&a;rp.subpassCount=1;rp.pSubpasses=&sub;rp.dependencyCount=2;rp.pDependencies=deps.data();VK(vkCreateRenderPass(device_,&rp,nullptr,&shadowPass_));
        for(unsigned i=0;i<3;++i){vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,i,1};VK(vkCreateImageView(device_,&vi,nullptr,&shadowViews_[i]));auto fb=vkinfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);fb.renderPass=shadowPass_;fb.attachmentCount=1;fb.pAttachments=&shadowViews_[i];fb.width=fb.height=side;fb.layers=1;VK(vkCreateFramebuffer(device_,&fb,nullptr,&shadowFrames_[i]));}
        auto samp=vkinfo<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);samp.magFilter=samp.minFilter=VK_FILTER_NEAREST;samp.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;samp.addressModeU=samp.addressModeV=samp.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;samp.borderColor=VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;VK(vkCreateSampler(device_,&samp,nullptr,&shadowSampler_));
        VkDescriptorImageInfo info{shadowSampler_,shadow_.view,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};auto write=vkinfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);write.dstSet=descriptor_;write.dstBinding=2;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&info;vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
    }
    void freeShadows()noexcept{
        if(shadowPipeline_)vkDestroyPipeline(device_,shadowPipeline_,nullptr);shadowPipeline_=VK_NULL_HANDLE;if(shadowLayout_)vkDestroyPipelineLayout(device_,shadowLayout_,nullptr);shadowLayout_=VK_NULL_HANDLE;
        for(auto& f:shadowFrames_){if(f)vkDestroyFramebuffer(device_,f,nullptr);f=VK_NULL_HANDLE;}for(auto& v:shadowViews_){if(v)vkDestroyImageView(device_,v,nullptr);v=VK_NULL_HANDLE;}
        if(shadowPass_)vkDestroyRenderPass(device_,shadowPass_,nullptr);shadowPass_=VK_NULL_HANDLE;if(shadowSampler_)vkDestroySampler(device_,shadowSampler_,nullptr);shadowSampler_=VK_NULL_HANDLE;freeTarget(shadow_);
    }
    void collectTime(){if(!timestampPending_)return;std::array<uint64_t,2> q{};const auto r=vkGetQueryPoolResults(device_,timestamps_,0,2,sizeof(q),q.data(),sizeof(uint64_t),VK_QUERY_RESULT_64_BIT);if(r==VK_SUCCESS)gpuMs_=double(timestampDelta(q[0],q[1],timestampBits_))*double(properties_.limits.timestampPeriod)/1e6;else if(r!=VK_NOT_READY)vkcheck(r,"GPU timestamp query");timestampPending_=false;}
    VkImageView imageView(VkImage image,VkFormat format,VkImageAspectFlags aspect){
        auto ci=vkinfo<VkImageViewCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO);ci.image=image;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.format=format;ci.subresourceRange={aspect,0,1,0,1};VkImageView view{};VK(vkCreateImageView(device_,&ci,nullptr,&view));return view;
    }
    void createDepth(){auto ci=vkinfo<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);ci.imageType=VK_IMAGE_TYPE_2D;ci.format=depthFormat_;ci.extent={sceneExtent_.width,sceneExtent_.height,1};ci.mipLevels=1;ci.arrayLayers=1;ci.samples=samples_;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;ci.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;VK(vkCreateImage(device_,&ci,nullptr,&depth_));
        VkMemoryRequirements r{};vkGetImageMemoryRequirements(device_,depth_,&r);auto a=vkinfo<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);a.allocationSize=r.size;a.memoryTypeIndex=memoryType(r.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device_,&a,nullptr,&depthMemory_));VK(vkBindImageMemory(device_,depth_,depthMemory_,0));depthView_=imageView(depth_,depthFormat_,VK_IMAGE_ASPECT_DEPTH_BIT);}
    void makeTarget(Target& t,VkSampleCountFlagBits samples,VkImageUsageFlags usage,VkFormat format=hdrFormat){
        auto ci=vkinfo<VkImageCreateInfo>(VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO);ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;ci.extent={sceneExtent_.width,sceneExtent_.height,1};ci.mipLevels=1;ci.arrayLayers=1;ci.samples=samples;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=usage;ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        VK(vkCreateImage(device_,&ci,nullptr,&t.image));VkMemoryRequirements req{};vkGetImageMemoryRequirements(device_,t.image,&req);auto a=vkinfo<VkMemoryAllocateInfo>(VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO);a.allocationSize=req.size;a.memoryTypeIndex=memoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);VK(vkAllocateMemory(device_,&a,nullptr,&t.memory));VK(vkBindImageMemory(device_,t.image,t.memory,0));t.view=imageView(t.image,format,VK_IMAGE_ASPECT_COLOR_BIT);
    }
    void freeTarget(Target& t)noexcept{if(t.view)vkDestroyImageView(device_,t.view,nullptr);if(t.image)vkDestroyImage(device_,t.image,nullptr);if(t.memory)vkFreeMemory(device_,t.memory,nullptr);t={};}
    void chooseSamples(){
        VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(physical_,hdrFormat,&fp);const auto required=VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;require((fp.optimalTilingFeatures&required)==required,"RGBA16F HDR attachment/filtering unavailable");
        VkImageFormatProperties hdr{},color{},depth{};VK(vkGetPhysicalDeviceImageFormatProperties(physical_,hdrFormat,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,0,&hdr));require(sceneExtent_.width<=hdr.maxExtent.width&&sceneExtent_.height<=hdr.maxExtent.height,"HDR extent unsupported");
        VK(vkGetPhysicalDeviceImageFormatProperties(physical_,hdrFormat,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,0,&color));VK(vkGetPhysicalDeviceImageFormatProperties(physical_,depthFormat_,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,0,&depth));
        require(uint64_t(sceneExtent_.width)*sceneExtent_.height*12<=256ull*1024*1024,"HDR/depth buffer budget exceeded");
        samples_=VK_SAMPLE_COUNT_1_BIT;const auto supported=color.sampleCounts&depth.sampleCounts&properties_.limits.framebufferColorSampleCounts&properties_.limits.framebufferDepthSampleCounts;
        require(sceneExtent_.width<=depth.maxExtent.width&&sceneExtent_.height<=depth.maxExtent.height,"Depth extent unsupported");
        const auto wanted=aa_==4?VK_SAMPLE_COUNT_4_BIT:aa_==2?VK_SAMPLE_COUNT_2_BIT:VK_SAMPLE_COUNT_1_BIT;
        if((supported&wanted)&&sceneExtent_.width<=color.maxExtent.width&&sceneExtent_.height<=color.maxExtent.height&&sceneExtent_.width<=depth.maxExtent.width&&sceneExtent_.height<=depth.maxExtent.height&&uint64_t(sceneExtent_.width)*sceneExtent_.height*(8+12*uint64_t(wanted))<=256ull*1024*1024)samples_=wanted;
        std::cout<<"HDR RGBA16F, requested AA="<<aa_<<", effective samples="<<unsigned(samples_)<<", FXAA="<<fxaa()<<'\n';
    }
    bool fxaa()const{return aa_==1||(aa_>=2&&samples_==VK_SAMPLE_COUNT_1_BIT);}
    void createPass(){
        const bool ms=samples_!=VK_SAMPLE_COUNT_1_BIT;
        std::array<VkAttachmentDescription,3> a{};
        a[0].format=hdrFormat;a[0].samples=samples_;a[0].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a[0].storeOp=ms?VK_ATTACHMENT_STORE_OP_DONT_CARE:VK_ATTACHMENT_STORE_OP_STORE;a[0].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a[0].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a[0].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a[0].finalLayout=ms?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        a[1].format=depthFormat_;a[1].samples=samples_;a[1].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a[1].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a[1].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a[1].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a[1].initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        a[2]=a[0];a[2].samples=VK_SAMPLE_COUNT_1_BIT;a[2].loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a[2].storeOp=VK_ATTACHMENT_STORE_OP_STORE;a[2].finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkAttachmentReference color{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},depth{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},resolve{2,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=1;sub.pColorAttachments=&color;sub.pDepthStencilAttachment=&depth;sub.pResolveAttachments=ms?&resolve:nullptr;
        std::array<VkSubpassDependency,2> deps{};auto& in=deps[0];in.srcSubpass=VK_SUBPASS_EXTERNAL;in.dstSubpass=0;in.srcStageMask=VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;in.dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;in.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        auto& out=deps[1];out.srcSubpass=0;out.dstSubpass=VK_SUBPASS_EXTERNAL;out.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;out.dstStageMask=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;out.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;out.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        auto ci=vkinfo<VkRenderPassCreateInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO);ci.attachmentCount=ms?3:2;ci.pAttachments=a.data();ci.subpassCount=1;ci.pSubpasses=&sub;ci.dependencyCount=2;ci.pDependencies=deps.data();VK(vkCreateRenderPass(device_,&ci,nullptr,&pass_));
        VkAttachmentDescription post=a[0];post.format=colorFormat_;post.samples=VK_SAMPLE_COUNT_1_BIT;post.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;post.storeOp=VK_ATTACHMENT_STORE_OP_STORE;post.finalLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;sub.pDepthStencilAttachment=nullptr;sub.pResolveAttachments=nullptr;ci.attachmentCount=1;ci.pAttachments=&post;in.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;in.dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;in.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;ci.dependencyCount=1;VK(vkCreateRenderPass(device_,&ci,nullptr,&postPass_));
    }
    void createPostResources(){
        auto sampler=vkinfo<VkSamplerCreateInfo>(VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO);sampler.magFilter=sampler.minFilter=VK_FILTER_LINEAR;sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;VK(vkCreateSampler(device_,&sampler,nullptr,&postSampler_));
        VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};auto dl=vkinfo<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);dl.bindingCount=1;dl.pBindings=&binding;VK(vkCreateDescriptorSetLayout(device_,&dl,nullptr,&postDescriptorLayout_));
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1};auto dp=vkinfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);dp.maxSets=1;dp.poolSizeCount=1;dp.pPoolSizes=&size;VK(vkCreateDescriptorPool(device_,&dp,nullptr,&postPool_));auto da=vkinfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);da.descriptorPool=postPool_;da.descriptorSetCount=1;da.pSetLayouts=&postDescriptorLayout_;VK(vkAllocateDescriptorSets(device_,&da,&postSet_));
        VkDescriptorImageInfo image{postSampler_,hdr_.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};auto write=vkinfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);write.dstSet=postSet_;write.dstBinding=0;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&image;vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
    }
    VkShaderModule shader(const char* name){const auto path=shaderDir()/name;auto words=readSpirv(path);std::cout<<"SPIR-V: "<<path.filename().string()<<" ("<<words.size()*4<<" bytes)\n";auto ci=vkinfo<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);ci.codeSize=words.size()*4;ci.pCode=words.data();VkShaderModule m{};VK(vkCreateShaderModule(device_,&ci,nullptr,&m));return m;}
    void createPipeline(){
        vert_=shader("parity-v3c2.vert.spv");frag_=shader("parity-v3c2.frag.spv");
        std::array<VkPipelineShaderStageCreateInfo,2> stages{};for(auto& s:stages){s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;s.pName="main";}stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vert_;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=frag_;
        VkVertexInputBindingDescription binding{0,sizeof(ProviderVertex),VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription,6> attrs{{{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(ProviderVertex,v)+offsetof(Vertex,position)},{1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(ProviderVertex,v)+offsetof(Vertex,normal)},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(ProviderVertex,v)+offsetof(Vertex,color)},{3,0,VK_FORMAT_R32G32_SFLOAT,offsetof(ProviderVertex,v)+offsetof(Vertex,uv)},{4,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(ProviderVertex,layer)},{5,0,VK_FORMAT_R32G32_SFLOAT,offsetof(ProviderVertex,specular)}}};
        auto vi=vkinfo<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&binding;vi.vertexAttributeDescriptionCount=static_cast<uint32_t>(attrs.size());vi.pVertexAttributeDescriptions=attrs.data();
        auto ia=vkinfo<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);ia.topology=wire_?VK_PRIMITIVE_TOPOLOGY_LINE_LIST:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        auto vp=vkinfo<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);vp.viewportCount=1;vp.scissorCount=1;
        auto raster=vkinfo<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;raster.lineWidth=1;
        auto ms=vkinfo<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);ms.rasterizationSamples=samples_;
        auto depth=vkinfo<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);depth.depthTestEnable=VK_TRUE;depth.depthWriteEnable=VK_TRUE;depth.depthCompareOp=VK_COMPARE_OP_LESS;depth.maxDepthBounds=1;
        VkPipelineColorBlendAttachmentState blend{};blend.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
        auto cb=vkinfo<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);cb.attachmentCount=1;cb.pAttachments=&blend;
        std::array<VkDynamicState,2> dyn{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};auto ds=vkinfo<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);ds.dynamicStateCount=static_cast<uint32_t>(dyn.size());ds.pDynamicStates=dyn.data();
        const VkPushConstantRange scenePush{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,68};
        const std::array sceneSetLayouts{descriptorLayout_,materialLayout_};
        auto scenePl=vkinfo<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        scenePl.setLayoutCount=static_cast<uint32_t>(sceneSetLayouts.size());
        scenePl.pSetLayouts=sceneSetLayouts.data();
        scenePl.pushConstantRangeCount=1;scenePl.pPushConstantRanges=&scenePush;
        VK(vkCreatePipelineLayout(device_,&scenePl,nullptr,&layout_));
        auto ci=vkinfo<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);ci.stageCount=static_cast<uint32_t>(stages.size());ci.pStages=stages.data();ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vp;ci.pRasterizationState=&raster;ci.pMultisampleState=&ms;ci.pDepthStencilState=&depth;ci.pColorBlendState=&cb;ci.pDynamicState=&ds;ci.layout=layout_;ci.renderPass=pass_;ci.subpass=0;VK(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline_));
        vkDestroyShaderModule(device_,vert_,nullptr);vert_=VK_NULL_HANDLE;vkDestroyShaderModule(device_,frag_,nullptr);frag_=VK_NULL_HANDLE;
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        // Shadow pipeline uses only position, with no color attachments.
        auto extra=[&](const char* vs,const char* fs,VkPipeline& output){VkShaderModule v{},f{};try{v=shader(vs);f=shader(fs);stages[0].module=v;stages[1].module=f;VK(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&output));}catch(...){if(v)vkDestroyShaderModule(device_,v,nullptr);if(f)vkDestroyShaderModule(device_,f,nullptr);throw;}vkDestroyShaderModule(device_,v,nullptr);vkDestroyShaderModule(device_,f,nullptr);};
        VkPushConstantRange shadowPush{VK_SHADER_STAGE_VERTEX_BIT,0,64};auto shadowPl=vkinfo<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);shadowPl.pushConstantRangeCount=1;shadowPl.pPushConstantRanges=&shadowPush;VK(vkCreatePipelineLayout(device_,&shadowPl,nullptr,&shadowLayout_));
        vi.vertexAttributeDescriptionCount=1;ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;cb.attachmentCount=0;cb.pAttachments=nullptr;ci.layout=shadowLayout_;ci.renderPass=shadowPass_;extra("parity-v3c2-shadow.vert.spv","parity-v3c2-shadow.frag.spv",shadowPipeline_);
        vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;vi.pVertexBindingDescriptions=nullptr;vi.pVertexAttributeDescriptions=nullptr;ms.rasterizationSamples=samples_;cb.attachmentCount=1;cb.pAttachments=&blend;ci.layout=layout_;ci.renderPass=pass_;depth.depthWriteEnable=depth.depthTestEnable=VK_FALSE;
        extra("parity-v3c2-post.vert.spv","parity-v3c2-sky.frag.spv",skyPipeline_);
        depth.depthTestEnable=VK_TRUE;blend.blendEnable=VK_TRUE;blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;blend.colorBlendOp=VK_BLEND_OP_ADD;blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;blend.alphaBlendOp=VK_BLEND_OP_ADD;
        extra("parity-v3c2-post.vert.spv","parity-grid09.frag.spv",gridPipeline_);
        blend.blendEnable=VK_FALSE;
        postVert_=shader("parity-v3c2-post.vert.spv");postFrag_=shader("parity-v3c2-post.frag.spv");stages[0].module=postVert_;stages[1].module=postFrag_;vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;vi.pVertexBindingDescriptions=nullptr;vi.pVertexAttributeDescriptions=nullptr;ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;depth.depthTestEnable=depth.depthWriteEnable=VK_FALSE;
        // Post-processing samples only the HDR target (set 0). Never reuse the
        // scene layout's set count: it also contains the material texture set.
        const VkPushConstantRange postPush{VK_SHADER_STAGE_FRAGMENT_BIT,0,16};
        const std::array postSetLayouts{postDescriptorLayout_};
        auto postPl=vkinfo<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        postPl.setLayoutCount=static_cast<uint32_t>(postSetLayouts.size());
        postPl.pSetLayouts=postSetLayouts.data();
        postPl.pushConstantRangeCount=1;postPl.pPushConstantRanges=&postPush;
        VK(vkCreatePipelineLayout(device_,&postPl,nullptr,&postLayout_));ci.layout=postLayout_;ci.renderPass=postPass_;VK(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&postPipeline_));vkDestroyShaderModule(device_,postVert_,nullptr);postVert_=VK_NULL_HANDLE;vkDestroyShaderModule(device_,postFrag_,nullptr);postFrag_=VK_NULL_HANDLE;
        // Overlay is composed after HDR/FXAA, in the same single-sample post pass.
        VkVertexInputBindingDescription ob{0,sizeof(PreviewOverlay::Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription,2> oa{{{0,0,VK_FORMAT_R32G32_SFLOAT,offsetof(PreviewOverlay::Vertex,xy)},{1,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(PreviewOverlay::Vertex,rgba)}}};
        vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&ob;vi.vertexAttributeDescriptionCount=2;vi.pVertexAttributeDescriptions=oa.data();
        blend.blendEnable=VK_TRUE;blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;blend.colorBlendOp=VK_BLEND_OP_ADD;blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;blend.alphaBlendOp=VK_BLEND_OP_ADD;
        extra("parity-v3c2-overlay.vert.spv","parity-v3c2-overlay.frag.spv",overlayPipeline_);
    }
    void freeSwapchain()noexcept{
#ifdef STRATUM_VULKAN_EDITOR
        freeMxScene();freeMx();
#endif
        for(auto& i:images_){if(i.framebuffer)vkDestroyFramebuffer(device_,i.framebuffer,nullptr);if(i.view)vkDestroyImageView(device_,i.view,nullptr);if(i.finished)vkDestroySemaphore(device_,i.finished,nullptr);}images_.clear();freeTarget(materialColor_);
        if(sceneFramebuffer_)vkDestroyFramebuffer(device_,sceneFramebuffer_,nullptr);sceneFramebuffer_=VK_NULL_HANDLE;
        if(overlayPipeline_)vkDestroyPipeline(device_,overlayPipeline_,nullptr);overlayPipeline_=VK_NULL_HANDLE;
        if(postPipeline_)vkDestroyPipeline(device_,postPipeline_,nullptr);postPipeline_=VK_NULL_HANDLE;if(postLayout_)vkDestroyPipelineLayout(device_,postLayout_,nullptr);postLayout_=VK_NULL_HANDLE;
        if(postVert_)vkDestroyShaderModule(device_,postVert_,nullptr);postVert_=VK_NULL_HANDLE;if(postFrag_)vkDestroyShaderModule(device_,postFrag_,nullptr);postFrag_=VK_NULL_HANDLE;
        if(postPool_)vkDestroyDescriptorPool(device_,postPool_,nullptr);postPool_=VK_NULL_HANDLE;postSet_=VK_NULL_HANDLE;if(postDescriptorLayout_)vkDestroyDescriptorSetLayout(device_,postDescriptorLayout_,nullptr);postDescriptorLayout_=VK_NULL_HANDLE;if(postSampler_)vkDestroySampler(device_,postSampler_,nullptr);postSampler_=VK_NULL_HANDLE;
        if(postPass_)vkDestroyRenderPass(device_,postPass_,nullptr);postPass_=VK_NULL_HANDLE;freeTarget(multisample_);freeTarget(hdr_);
        if(skyPipeline_)vkDestroyPipeline(device_,skyPipeline_,nullptr);skyPipeline_=VK_NULL_HANDLE;if(gridPipeline_)vkDestroyPipeline(device_,gridPipeline_,nullptr);gridPipeline_=VK_NULL_HANDLE;freeShadows();
        if(pipeline_)vkDestroyPipeline(device_,pipeline_,nullptr);pipeline_=VK_NULL_HANDLE;
        if(layout_)vkDestroyPipelineLayout(device_,layout_,nullptr);layout_=VK_NULL_HANDLE;
        if(vert_)vkDestroyShaderModule(device_,vert_,nullptr);vert_=VK_NULL_HANDLE;if(frag_)vkDestroyShaderModule(device_,frag_,nullptr);frag_=VK_NULL_HANDLE;
        if(pass_)vkDestroyRenderPass(device_,pass_,nullptr);pass_=VK_NULL_HANDLE;
        if(depthView_)vkDestroyImageView(device_,depthView_,nullptr);depthView_=VK_NULL_HANDLE;if(depth_)vkDestroyImage(device_,depth_,nullptr);depth_=VK_NULL_HANDLE;if(depthMemory_)vkFreeMemory(device_,depthMemory_,nullptr);depthMemory_=VK_NULL_HANDLE;
        freeBuffer(pixels_);if(swapchain_)vkDestroySwapchainKHR(device_,swapchain_,nullptr);swapchain_=VK_NULL_HANDLE;
    }
    void createSceneTargets(){
        chooseSamples();makeTarget(hdr_,VK_SAMPLE_COUNT_1_BIT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);if(samples_!=VK_SAMPLE_COUNT_1_BIT)makeTarget(multisample_,samples_,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        createDepth();createPass();createPostResources();createShadows();createPipeline();
        std::array<VkImageView,3> sceneViews{multisample_.view?multisample_.view:hdr_.view,depthView_,hdr_.view};auto sceneFb=vkinfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);sceneFb.renderPass=pass_;sceneFb.attachmentCount=multisample_.view?3:2;sceneFb.pAttachments=sceneViews.data();sceneFb.width=sceneExtent_.width;sceneFb.height=sceneExtent_.height;sceneFb.layers=1;VK(vkCreateFramebuffer(device_,&sceneFb,nullptr,&sceneFramebuffer_));
    }
    void recreateMaterialTarget(uint32_t side){
        VK(vkDeviceWaitIdle(device_));VK(vkResetCommandPool(device_,pool_,0));freeSwapchain();
        extent_=sceneExtent_={side,side};colorFormat_=VK_FORMAT_R8G8B8A8_SRGB;
        createSceneTargets();
        makeTarget(materialColor_,VK_SAMPLE_COUNT_1_BIT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,colorFormat_);
        images_.resize(1);auto& im=images_.front();im.image=materialColor_.image;
        auto f=vkinfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);f.renderPass=postPass_;f.attachmentCount=1;f.pAttachments=&materialColor_.view;f.width=side;f.height=side;f.layers=1;VK(vkCreateFramebuffer(device_,&f,nullptr,&im.framebuffer));
        createBuffer(pixels_,VkDeviceSize(side)*side*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);dirty_=false;++generations_;
    }
    bool recreate(VkExtent2D client){
        VK(vkDeviceWaitIdle(device_));VK(vkResetCommandPool(device_,pool_,0));freeSwapchain();
        VkSurfaceCapabilitiesKHR caps{};VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_,surface_,&caps));
        extent_=caps.currentExtent.width!=UINT32_MAX?caps.currentExtent:VkExtent2D{std::clamp(client.width,caps.minImageExtent.width,caps.maxImageExtent.width),std::clamp(client.height,caps.minImageExtent.height,caps.maxImageExtent.height)};
        if(!extent_.width||!extent_.height)return false;
        sceneExtent_=externalScene_?requestedExtent_:extent_;require(sceneExtent_.width&&sceneExtent_.height,"Zero scene extent");
        if(gallery_&&!editor_&&!externalScene_){auto next=gallery_->render(extent_.width,extent_.height,lab_);require(next.indices==batch_.indices&&next.textures==batch_.textures,"Static gallery resources changed unexpectedly");batch_.vp=next.vp;batch_.cameraEye=next.cameraEye;batch_.sun=next.sun;}
        require(extent_.width<=8192&&extent_.height<=8192,"Preview extent exceeds 8192 limit");
        require(caps.supportedUsageFlags&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,"Swapchain color attachment unavailable");if(test_)require(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT,"Swapchain diagnostic transfer source unavailable");
        uint32_t n=0;VK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_,surface_,&n,nullptr));std::vector<VkSurfaceFormatKHR> fs(n);VK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_,surface_,&n,fs.data()));
        VkSurfaceFormatKHR chosen{};bool found=false;for(auto f:fs)if(supportedFormat(f)){if(!found||srgb(f.format)||f.format==VK_FORMAT_UNDEFINED){chosen=f;if(chosen.format==VK_FORMAT_UNDEFINED)chosen.format=VK_FORMAT_B8G8R8A8_SRGB;found=true;}if(srgb(chosen.format))break;}require(found,"No supported 8-bit sRGB color-space surface format");colorFormat_=chosen.format;
        auto count=caps.minImageCount+1;if(caps.maxImageCount)count=std::min(count,caps.maxImageCount);
        VkCompositeAlphaFlagBitsKHR alpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;for(auto a:{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})if(caps.supportedCompositeAlpha&a){alpha=a;break;}
        auto ci=vkinfo<VkSwapchainCreateInfoKHR>(VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR);ci.surface=surface_;ci.minImageCount=count;ci.imageFormat=colorFormat_;ci.imageColorSpace=chosen.colorSpace;ci.imageExtent=extent_;ci.imageArrayLayers=1;ci.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;if(test_)ci.imageUsage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;ci.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;ci.preTransform=caps.currentTransform;ci.compositeAlpha=alpha;ci.presentMode=VK_PRESENT_MODE_FIFO_KHR;if(!vsync_){uint32_t modesCount=0;VK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_,surface_,&modesCount,nullptr));std::vector<VkPresentModeKHR> modes(modesCount);VK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_,surface_,&modesCount,modes.data()));for(auto mode:{VK_PRESENT_MODE_IMMEDIATE_KHR,VK_PRESENT_MODE_MAILBOX_KHR})if(std::find(modes.begin(),modes.end(),mode)!=modes.end()){ci.presentMode=mode;break;}}presentMode_=ci.presentMode;ci.clipped=VK_TRUE;VK(vkCreateSwapchainKHR(device_,&ci,nullptr,&swapchain_));
        VK(vkGetSwapchainImagesKHR(device_,swapchain_,&n,nullptr));std::vector<VkImage> handles(n);VK(vkGetSwapchainImagesKHR(device_,swapchain_,&n,handles.data()));images_.resize(n);
        createSceneTargets();
        for(uint32_t i=0;i<n;++i){auto& im=images_[i];im.image=handles[i];im.view=imageView(im.image,colorFormat_,VK_IMAGE_ASPECT_COLOR_BIT);auto f=vkinfo<VkFramebufferCreateInfo>(VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO);f.renderPass=postPass_;f.attachmentCount=1;f.pAttachments=&im.view;f.width=extent_.width;f.height=extent_.height;f.layers=1;VK(vkCreateFramebuffer(device_,&f,nullptr,&im.framebuffer));auto sem=vkinfo<VkSemaphoreCreateInfo>(VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO);VK(vkCreateSemaphore(device_,&sem,nullptr,&im.finished));}
        if(test_)createBuffer(pixels_,VkDeviceSize(extent_.width)*extent_.height*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        client_=client;dirty_=false;++generations_;std::cout<<"Swapchain "<<generations_<<": "<<extent_.width<<'x'<<extent_.height<<", "<<n<<" images\n";return true;
    }
    void record(SurfaceImage& im){
        const auto matrix=(gallery_||externalScene_)?clipCorrection()*batch_.vp:camera(extent_.width,extent_.height);
        const bool ortho=externalScene_?externalOrtho_:editor_&&editor_->orthographic();
        auto lighting=lightingUniform(matrix,batch_.cameraEye,batch_.sun,shadowSize_,sky_&&!ortho,grid_,externalScene_?externalPlane_:editor_?editor_->plane():0u,ortho);lighting.gridDisplay.x=stratum::grid::renderScale(sceneExtent_.width,sceneExtent_.height,extent_.width,extent_.height);if(editor_)lighting.gridOptions.z=batch_.gridStep;if(externalScene_){lighting.gridOptions.z=externalGridStep_;lighting.gridOptions.w=sourceLighting_?0.f:1.f;}void* uniform=nullptr;VK(vkMapMemory(device_,lightingBuffer_.memory,0,sizeof(lighting),0,&uniform));std::memcpy(uniform,&lighting,sizeof(lighting));vkUnmapMemory(device_,lightingBuffer_.memory);

        VK(vkResetCommandPool(device_,pool_,0));auto begin=vkinfo<VkCommandBufferBeginInfo>(VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO);begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;VK(vkBeginCommandBuffer(cmd_,&begin));
        if(timestamps_){vkCmdResetQueryPool(cmd_,timestamps_,0,2);vkCmdWriteTimestamp(cmd_,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,timestamps_,0);}
        lastShadowDraws_=0;const unsigned side=std::max(shadowSize_,1u);VkViewport sv{0,0,float(side),float(side),0,1};VkRect2D ss{{0,0},{side,side}};VkClearValue sd{};sd.depthStencil={1,0};
        VkDeviceSize zero=0;
        for(unsigned c=0;c<3;++c){
            auto sr=vkinfo<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);sr.renderPass=shadowPass_;sr.framebuffer=shadowFrames_[c];sr.renderArea=ss;sr.clearValueCount=1;sr.pClearValues=&sd;
            vkCmdBeginRenderPass(cmd_,&sr,VK_SUBPASS_CONTENTS_INLINE);
            if(shadowSize_&&indexCount_){
                vkCmdSetViewport(cmd_,0,1,&sv);vkCmdSetScissor(cmd_,0,1,&ss);
                vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,shadowPipeline_);
                vkCmdPushConstants(cmd_,shadowLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,64,lighting.lightVp[c].data());
                vkCmdBindVertexBuffers(cmd_,0,1,&vertices_.handle,&zero);vkCmdBindIndexBuffer(cmd_,indices_.handle,0,VK_INDEX_TYPE_UINT32);
                const bool split=std::ranges::any_of(batch_.mxDraws,[](const auto& packet){return packet.draw.render.blend!=STRATUM_MX_OPAQUE;});
                if(!split){vkCmdDrawIndexed(cmd_,indexCount_,1,0,0,0);++lastShadowDraws_;}
                else{
                    for(const auto& range:batch_.ranges){
                        if(range.mxDraw>=0&&batch_.mxDraws[range.mxDraw].draw.render.blend!=STRATUM_MX_OPAQUE)continue;
                        vkCmdDrawIndexed(cmd_,range.count,1,range.first,0,0);++lastShadowDraws_;
                    }
#ifdef STRATUM_VULKAN_EDITOR
                    for(size_t i=0;i<batch_.mxDraws.size();++i)
                        if(batch_.mxDraws[i].draw.render.blend==STRATUM_MX_MASKED&&recordSceneMx(static_cast<int32_t>(i),&lighting.lightVp[c]))
                            ++lastShadowDraws_;
#endif
                }
            }
            vkCmdEndRenderPass(cmd_);
        }
        std::array<VkClearValue,2> clear{};std::copy_n(batch_.clear,4,clear[0].color.float32);clear[1].depthStencil={1,0};auto rp=vkinfo<VkRenderPassBeginInfo>(VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO);rp.renderPass=pass_;rp.framebuffer=sceneFramebuffer_;rp.renderArea={{0,0},sceneExtent_};rp.clearValueCount=static_cast<uint32_t>(clear.size());rp.pClearValues=clear.data();vkCmdBeginRenderPass(cmd_,&rp,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline_);VkViewport viewport{0,0,float(sceneExtent_.width),float(sceneExtent_.height),0,1};VkRect2D scissor{{0,0},sceneExtent_};vkCmdSetViewport(cmd_,0,1,&viewport);vkCmdSetScissor(cmd_,0,1,&scissor);
        {
        if(sky_&&!ortho){vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,skyPipeline_);vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&descriptor_,0,nullptr);vkCmdDraw(cmd_,3,1,0,0);vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline_);}
        struct Push{Mat4 matrix;uint32_t texture;};
        const Push push{matrix,textured_?1u:0u};
        static_assert(sizeof(Push)==68);
        vkCmdPushConstants(cmd_,layout_,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,68,&push);
        vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&descriptor_,0,nullptr);
        if(indexCount_){
            vkCmdBindVertexBuffers(cmd_,0,1,&vertices_.handle,&zero);
            vkCmdBindIndexBuffer(cmd_,indices_.handle,0,VK_INDEX_TYPE_UINT32);
            auto bindTextures=[&](const TextureSlots& slots){
                const auto set=materialSets_.at(slots);
                vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,1,1,&set,0,nullptr);
            };
            if(wire_||batch_.ranges.empty()){
                bindTextures({});
                vkCmdDrawIndexed(cmd_,indexCount_,1,0,0,0);
            }else{
                for(const auto& range:batch_.ranges){
#ifdef STRATUM_VULKAN_EDITOR
                    if(range.mxDraw>=0&&mxpass::blended(batch_.mxDraws[range.mxDraw].draw.render.blend))continue;
                    if(recordSceneMx(range.mxDraw)){
                        // Restore the ordinary layout, geometry and push constants after MaterialX.
                        vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline_);
                        vkCmdPushConstants(cmd_,layout_,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,68,&push);
                        vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,layout_,0,1,&descriptor_,0,nullptr);
                        vkCmdBindVertexBuffers(cmd_,0,1,&vertices_.handle,&zero);vkCmdBindIndexBuffer(cmd_,indices_.handle,0,VK_INDEX_TYPE_UINT32);
                        continue;
                    }
#endif
                    bindTextures(range.textures);
                    vkCmdDrawIndexed(cmd_,range.count,1,range.first,0,0);
                }
            }
        }
        if(grid_){vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,gridPipeline_);vkCmdDraw(cmd_,3,1,0,0);}
#ifdef STRATUM_VULKAN_EDITOR
        if(mxRendering_)recordMx();
        std::vector<int32_t> transparent;
        const Vec3 forward{lighting.forwardSky.x,lighting.forwardSky.y,lighting.forwardSky.z};
        for(size_t i=0;i<batch_.mxDraws.size();++i)
            if(mxpass::blended(batch_.mxDraws[i].draw.render.blend))transparent.push_back(static_cast<int32_t>(i));
        std::ranges::stable_sort(transparent,{},[&](int32_t i){return -Dot(batch_.mxDraws[i].draw.sortCenter,forward);});
        for(const auto index:transparent)recordSceneMx(index);
#endif
        }
        vkCmdEndRenderPass(cmd_);
        viewport.width=float(extent_.width);viewport.height=float(extent_.height);scissor.extent=extent_;rp.renderArea.extent=extent_;rp.renderPass=postPass_;rp.framebuffer=im.framebuffer;rp.clearValueCount=0;rp.pClearValues=nullptr;vkCmdBeginRenderPass(cmd_,&rp,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,postPipeline_);vkCmdSetViewport(cmd_,0,1,&viewport);vkCmdSetScissor(cmd_,0,1,&scissor);struct PostPush{float exposure;int32_t fxaa,preview,encode;};static_assert(sizeof(PostPush)==16);const PostPush post{exposure_,fxaa()?1:0,(gallery_||externalScene_)&&sourceLighting_?1:0,srgb(colorFormat_)?0:1};vkCmdPushConstants(cmd_,postLayout_,VK_SHADER_STAGE_FRAGMENT_BIT,0,16,&post);vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,postLayout_,0,1,&postSet_,0,nullptr);vkCmdDraw(cmd_,3,1,0,0);
        const auto overlayCount=externalScene_?externalOverlayCount_:editor_?static_cast<uint32_t>(editor_->overlay().data().size()):0u;if(overlayCount){vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,overlayPipeline_);vkCmdBindVertexBuffers(cmd_,0,1,&overlayBuffer_.handle,&zero);vkCmdDraw(cmd_,overlayCount,1,0,0);}
        vkCmdEndRenderPass(cmd_);
        if(timestamps_)vkCmdWriteTimestamp(cmd_,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps_,1);
        auto barrier=vkinfo<VkImageMemoryBarrier>(VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER);barrier.image=im.image;barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};barrier.oldLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;barrier.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        if(test_||offscreenMaterial_){barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;vkCmdPipelineBarrier(cmd_,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={extent_.width,extent_.height,1};vkCmdCopyImageToBuffer(cmd_,im.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,pixels_.handle,1,&copy);
            auto host=vkinfo<VkBufferMemoryBarrier>(VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER);host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;host.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;host.buffer=pixels_.handle;host.size=VK_WHOLE_SIZE;vkCmdPipelineBarrier(cmd_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;}
        if(offscreenMaterial_){VK(vkEndCommandBuffer(cmd_));return;}
        barrier.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;barrier.dstAccessMask=0;vkCmdPipelineBarrier(cmd_,test_?VK_PIPELINE_STAGE_TRANSFER_BIT:VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,nullptr,0,nullptr,1,&barrier);VK(vkEndCommandBuffer(cmd_));
    }
public:
    Preview(HWND window,bool test,bool validation):window_(window),test_(test),validation_(validation){}
    ~Preview(){shutdown();}
    void init(const std::filesystem::path& galleryPath={}){instance();selectDevice();if(!galleryPath.empty()){gallery_=std::make_unique<Gallery>();const auto count=gallery_->load(galleryPath);batch_=gallery_->render(960,640);require(batch_.draws==count&&batch_.textures.size()>=2,"Gallery draw/material count mismatch");std::cout<<"World/RenderDemo: "<<count<<" entities, "<<batch_.textures.size()<<" textures\n";}else {appendPreview(batch_,scene(test_));if(test_){for(size_t i=batch_.vertices.size()-8;i<batch_.vertices.size()-4;++i){batch_.vertices[i].v.color.y=4.f;batch_.vertices[i].unlit=1.f;}}}indexCount_=static_cast<uint32_t>(batch_.indices.size());upload(vertices_,batch_.vertices.size()*sizeof(ProviderVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,batch_.vertices.data());upload(indices_,batch_.indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_ACCESS_INDEX_READ_BIT,batch_.indices.data());createMaterialResources();std::cout<<"Geometry: "<<batch_.vertices.size()<<" vertices, "<<indexCount_/3<<" triangles\n";}
    // Embedded mode shares the bridge's World and controller. No readback or local session.
    void initExternal(){externalScene_=true;instance();selectDevice();createMaterialResources();createBuffer(overlayBuffer_,PreviewOverlay::maxVertices*sizeof(PreviewOverlay::Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);}
    // Separate, lazily allocated GPU device: no HWND, no swapchain, no present.
    void initMaterial(){require(!instance_,"Preview already initialized");offscreenMaterial_=true;externalScene_=true;instance();selectDevice();createMaterialResources();aa_=1;}
    std::vector<uint8_t> materialFrame(Batch next,uint32_t side){
        require(offscreenMaterial_&&side==384,"Invalid material render target");
        const auto vp=next.vp;const auto cameraEye=next.cameraEye;
        externalFrame(std::move(next),vp,cameraEye,side,side,false,false,true,false,0,PreviewOverlay{});
        if(dirty_||!materialColor_.image)recreateMaterialTarget(side);
        VK(vkResetCommandPool(device_,pool_,0));
        record(images_.front());VK(vkResetFences(device_,1,&fence_));
        auto sub=vkinfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);sub.commandBufferCount=1;sub.pCommandBuffers=&cmd_;VK(vkQueueSubmit(queue_,1,&sub,fence_));timestampPending_=timestamps_!=VK_NULL_HANDLE;
        VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));collectTime();require(!errors(),"Vulkan material preview validation error");
        // Vulkan copy is top-down; the shared BMP encoder expects bottom-up RGBA.
        std::vector<uint8_t> rgba(size_t(side)*side*4);void* mapped=nullptr;VK(vkMapMemory(device_,pixels_.memory,0,pixels_.bytes,0,&mapped));
        const auto* bytes=static_cast<const uint8_t*>(mapped);const size_t stride=size_t(side)*4;
        for(uint32_t y=0;y<side;++y)std::memcpy(rgba.data()+y*stride,bytes+(side-1-y)*stride,stride);
        vkUnmapMemory(device_,pixels_.memory);return rgba;
    }
#ifdef STRATUM_VULKAN_EDITOR
    std::vector<uint8_t> materialXFrame(const mxvk::Json& report,const MxCapture& draw,uint32_t side,uint32_t& compiled,bool stage,bool flat){
        require(offscreenMaterial_&&side==384&&!draw.indices.empty()&&!draw.vertices.empty(),"Invalid MaterialX Vulkan preview");
        const auto& profile=report.at("previewCompatibility");
        require(report.at("compiler")=="MaterialX ShaderGen"&&report.at("execution")=="not-executed"&&
            profile.value("standardSurface",profile.at("opaqueStandardSurface").get<bool>()),"Unsupported MaterialX Vulkan preview contract");
        Batch scene;
        scene.sun=draw.light;std::copy_n(draw.clear.data(),4,scene.clear);
        if(stage){
            auto geometry=demo::plane();
            const auto transform=stratum::preview_geometry::materialStageTransform(flat);
            for(auto& point:geometry.vertices){
                point.position=TransformPointAffine(transform,point.position);
                point.color=stratum::preview_geometry::materialStageColor;
            }
            appendPreview(scene,geometry);
        }
        externalFrame(std::move(scene),draw.vp,draw.eye,side,side,false,false,true,false,0,PreviewOverlay{});
        if(dirty_||!materialColor_.image)recreateMaterialTarget(side);
        const auto& shader=report.at("vulkan");const auto vertex=shader.at("vertex").get<std::string>(),fragment=shader.at("fragment").get<std::string>();
        compiled=0;
        if(!mxPipeline_||vertex!=mxPipeline_->vertex||fragment!=mxPipeline_->fragment||!mxPipelineState(*mxPipeline_,draw.render)){
            auto replacement=buildMxPipeline(vertex,fragment,draw.render);if(mxPipeline_)freeMxPipeline(*mxPipeline_);mxPipeline_=std::move(replacement);compiled=1;
        }
        updateMxResources(report,draw);
        mxRendering_=true;
        try{record(images_.front());mxRendering_=false;}catch(...){mxRendering_=false;throw;}
        VK(vkResetFences(device_,1,&fence_));auto sub=vkinfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);sub.commandBufferCount=1;sub.pCommandBuffers=&cmd_;VK(vkQueueSubmit(queue_,1,&sub,fence_));timestampPending_=timestamps_!=VK_NULL_HANDLE;
        VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));collectTime();require(!errors(),"Vulkan MaterialX preview validation error");
        std::vector<uint8_t> rgba(size_t(side)*side*4);void* mapped=nullptr;VK(vkMapMemory(device_,pixels_.memory,0,pixels_.bytes,0,&mapped));const auto* bytes=static_cast<const uint8_t*>(mapped);const size_t stride=size_t(side)*4;
        for(uint32_t y=0;y<side;++y)std::memcpy(rgba.data()+y*stride,bytes+(side-1-y)*stride,stride);vkUnmapMemory(device_,pixels_.memory);return rgba;
    }
#endif
    void externalVsync(bool enabled){if(vsync_!=enabled){vsync_=enabled;dirty_=true;}}
    int actualInterval()const noexcept{return presentMode_==VK_PRESENT_MODE_FIFO_KHR?1:0;}
    const char* adapter()const noexcept{return properties_.deviceName;}
    std::string apiVersion()const{return std::to_string(VK_VERSION_MAJOR(properties_.apiVersion))+"."+std::to_string(VK_VERSION_MINOR(properties_.apiVersion));}
    uint32_t draws()const noexcept{return batch_.draws;}

    uint64_t sampledImageBytes()const noexcept {
        uint64_t bytes=0;
        for(const auto& [source,image]:sampledImages_)bytes+=image.bytes;
        return bytes;
    }
#ifdef STRATUM_VULKAN_EDITOR
    uint32_t materialXSceneDraws()const noexcept{return mxSceneExecuted_;}
    uint32_t materialXSceneFailures()const noexcept{return mxSceneFailed_;}
    uint64_t materialXSceneCompiles()const noexcept{return mxSceneCompiles_;}
    uint32_t materialXScenePipelines()const noexcept{return static_cast<uint32_t>(mxScenePipelines_.size());}
#endif
    uint64_t storageBytes()const noexcept{return
#ifdef STRATUM_VULKAN_EDITOR
    sceneMxStorage()+
#endif
    vertices_.bytes+indices_.bytes+overlayBuffer_.bytes+lightingBuffer_.bytes+sampledImageBytes()+uint64_t(sceneExtent_.width)*sceneExtent_.height*(samples_==VK_SAMPLE_COUNT_1_BIT?12:8+12*uint64_t(samples_))+uint64_t(std::max(shadowSize_,1u))*std::max(shadowSize_,1u)*3*(shadowFormat_==VK_FORMAT_D32_SFLOAT?4:2);}
    uint32_t triangles()const noexcept{return wire_?indexCount_/6:indexCount_/3;}
    void externalFrame(std::optional<Batch> submitted,const Mat4& vp,Vec3 eye,uint32_t width,uint32_t height,bool ortho,bool wire,bool source,bool grid,unsigned plane,const PreviewOverlay& overlay){
        require(externalScene_,"Not an embedded device");
        VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));collectTime();
        if(submitted){auto next=std::move(*submitted);
        if(wire){std::vector<uint32_t> edges;edges.reserve(next.indices.size()*2);for(size_t i=0;i<next.indices.size();i+=3){const auto a=next.indices[i],b=next.indices[i+1],c=next.indices[i+2];edges.insert(edges.end(),{a,b,b,c,c,a});}next.indices=std::move(edges);}
        refreshMaterialSets(next,next.textures!=batch_.textures);
        const bool geometryChange=next.indices!=batch_.indices||next.vertices.size()!=batch_.vertices.size()||(!next.vertices.empty()&&std::memcmp(next.vertices.data(),batch_.vertices.data(),next.vertices.size()*sizeof(ProviderVertex))!=0);
        if(geometryChange){VK(vkResetCommandPool(device_,pool_,0));freeBuffer(vertices_);freeBuffer(indices_);indexCount_=static_cast<uint32_t>(next.indices.size());if(indexCount_){upload(vertices_,next.vertices.size()*sizeof(ProviderVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,next.vertices.data());upload(indices_,next.indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_ACCESS_INDEX_READ_BIT,next.indices.data());}}
        batch_=std::move(next);
#ifdef STRATUM_VULKAN_EDITOR
        mxSceneDirty_=true;
#endif
        }
        batch_.vp=vp;batch_.cameraEye=eye;
        if(requestedExtent_.width!=width||requestedExtent_.height!=height){requestedExtent_={width,height};dirty_=true;}
        externalOrtho_=ortho;externalPlane_=plane;externalGridStep_=batch_.gridStep;sourceLighting_=source;grid_=grid;
        if(wire_!=wire){wire_=wire;dirty_=true;}
        const auto& data=overlay.data();externalOverlayCount_=static_cast<uint32_t>(data.size());if(!data.empty()){void* mapped=nullptr;VK(vkMapMemory(device_,overlayBuffer_.memory,0,data.size()*sizeof(PreviewOverlay::Vertex),0,&mapped));std::memcpy(mapped,data.data(),data.size()*sizeof(PreviewOverlay::Vertex));vkUnmapMemory(device_,overlayBuffer_.memory);}
    }
    EditorSession& enableEditor(){require(gallery_!=nullptr,"Editor preview requires --gallery");editor_=std::make_unique<EditorSession>(*gallery_,window_);editor_->showStats(!test_);createBuffer(overlayBuffer_,PreviewOverlay::maxVertices*sizeof(PreviewOverlay::Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);return *editor_;}
    void view(bool lab){if(!editor_&&gallery_&&lab_!=lab){lab_=lab;dirty_=true;}}
    void textures(bool enabled){textured_=enabled;}
    void settings(unsigned aa,float exposure){if(aa_!=aa){aa_=aa;dirty_=true;}exposure_=std::clamp(exposure,-4.f,4.f);}
    void lightingSettings(unsigned shadow,bool sky,bool grid){if(shadowSize_!=shadow||sky_!=sky||grid_!=grid){std::cout<<"Lighting: CSM "<<shadow<<", sky "<<sky<<", grid "<<grid<<'\n';}if(shadowSize_!=shadow){shadowSize_=shadow;dirty_=true;}sky_=sky;grid_=grid;}
    void captureLightingBaseline(){require(test_,"Only diagnostic mode can capture pixels");lightingBaseline_=diagnosticPixels_;}
    size_t darkenedPixels()const{require(lightingBaseline_.size()==diagnosticPixels_.size()&&!lightingBaseline_.empty(),"Lighting baseline extent mismatch");size_t changed=0;for(size_t i=0;i<diagnosticPixels_.size();i+=4){int before=lightingBaseline_[i]+lightingBaseline_[i+1]+lightingBaseline_[i+2],after=diagnosticPixels_[i]+diagnosticPixels_[i+1]+diagnosticPixels_[i+2];if(before-after>15)++changed;}return changed;}
    bool centerMatchesBaseline()const{if(lightingBaseline_.size()!=diagnosticPixels_.size()||diagnosticPixels_.empty())return false;const auto i=(size_t(extent_.height/2)*extent_.width+extent_.width/2)*4;return std::equal(diagnosticPixels_.begin()+i,diagnosticPixels_.begin()+i+4,lightingBaseline_.begin()+i);}
    unsigned shadowDraws()const{return lastShadowDraws_;}
    double gpuTime()const{return gpuMs_;}
    bool timerSupported()const{return timestamps_!=VK_NULL_HANDLE;}
    unsigned effectiveSamples()const{return unsigned(samples_);}
    bool effectiveFxaa()const{return fxaa();}
    uint64_t pixelHash()const{return pixelHash_;}
    unsigned centerGreen()const{return centerGreen_;}
    bool frame(){
        require(!offscreenMaterial_,"Offscreen material device cannot present");
        RECT r{};if(IsIconic(window_)||!GetClientRect(window_,&r)||r.right<=r.left||r.bottom<=r.top)return false;
        VkExtent2D client{static_cast<uint32_t>(r.right-r.left),static_cast<uint32_t>(r.bottom-r.top)};
        VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));collectTime();
        if(editor_){
            const auto now=std::chrono::steady_clock::now();if(now-editorFpsStart_>=std::chrono::seconds(1)){editorFps_=static_cast<unsigned>(std::lround(editorFpsFrames_/std::chrono::duration<double>(now-editorFpsStart_).count()));editorFpsFrames_=0;editorFpsStart_=now;}editor_->tick(std::chrono::duration<float>(now-editorTick_).count(),batch_.draws,editorFps_);editorTick_=now;
            if(!editor_->surface().usable())return false;
            const auto f=editor_->demoFrame(presented_+1);const auto v=editor_->demoViewport();
            if(editor_->takeGeometryDirty()){
                auto next=gallery_->submit(f,v);refreshMaterialSets(next,next.textures!=batch_.textures);require(!next.vertices.empty()&&!next.indices.empty(),"Editor preview empty geometry");
                // Fence is complete and old command buffers are reset before destroying buffers.
                VK(vkResetCommandPool(device_,pool_,0));freeBuffer(vertices_);freeBuffer(indices_);
                indexCount_=static_cast<uint32_t>(next.indices.size());upload(vertices_,next.vertices.size()*sizeof(ProviderVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,next.vertices.data());upload(indices_,next.indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_ACCESS_INDEX_READ_BIT,next.indices.data());batch_=std::move(next);
            }
            batch_.cameraEye={v.camera.eye[0],v.camera.eye[1],v.camera.eye[2]};batch_.vp=editorVp(f.width,f.height,batch_.cameraEye,{v.camera.target[0],v.camera.target[1],v.camera.target[2]},{v.up[0],v.up[1],v.up[2]},v.camera.ortho_half_height,v.fov_degrees,f.orthographic!=0);
            const auto& data=editor_->overlay().data();if(!data.empty()){void* mapped=nullptr;VK(vkMapMemory(device_,overlayBuffer_.memory,0,data.size()*sizeof(PreviewOverlay::Vertex),0,&mapped));std::memcpy(mapped,data.data(),data.size()*sizeof(PreviewOverlay::Vertex));vkUnmapMemory(device_,overlayBuffer_.memory);}
        }
        if(dirty_||client.width!=client_.width||client.height!=client_.height)if(!recreate(client))return false;
        VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));
#ifdef STRATUM_VULKAN_EDITOR
        // Resource uploads must finish before acquiring and recording the swapchain image.
        if(externalScene_)prepareSceneMx();
#endif
        VK(vkResetCommandPool(device_,pool_,0));uint32_t index=0;const auto acquire=vkAcquireNextImageKHR(device_,swapchain_,1'000'000'000ull,available_,VK_NULL_HANDLE,&index);
        if(acquire==VK_ERROR_OUT_OF_DATE_KHR){dirty_=true;return false;}if(acquire==VK_TIMEOUT||acquire==VK_NOT_READY)return false;if(acquire!=VK_SUBOPTIMAL_KHR)vkcheck(acquire,"Acquire image");
        auto& image=images_.at(index);record(image);VK(vkResetFences(device_,1,&fence_));
        VkPipelineStageFlags wait=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;auto sub=vkinfo<VkSubmitInfo>(VK_STRUCTURE_TYPE_SUBMIT_INFO);sub.waitSemaphoreCount=1;sub.pWaitSemaphores=&available_;sub.pWaitDstStageMask=&wait;sub.commandBufferCount=1;sub.pCommandBuffers=&cmd_;sub.signalSemaphoreCount=1;sub.pSignalSemaphores=&image.finished;VK(vkQueueSubmit(queue_,1,&sub,fence_));timestampPending_=timestamps_!=VK_NULL_HANDLE;
        auto present=vkinfo<VkPresentInfoKHR>(VK_STRUCTURE_TYPE_PRESENT_INFO_KHR);present.waitSemaphoreCount=1;present.pWaitSemaphores=&image.finished;present.swapchainCount=1;present.pSwapchains=&swapchain_;present.pImageIndices=&index;const auto result=vkQueuePresentKHR(queue_,&present);
        if(result==VK_ERROR_OUT_OF_DATE_KHR||result==VK_SUBOPTIMAL_KHR||acquire==VK_SUBOPTIMAL_KHR)dirty_=true;
        if(result!=VK_ERROR_OUT_OF_DATE_KHR&&result!=VK_SUBOPTIMAL_KHR)vkcheck(result,"Present image");
        if(test_){VK(vkWaitForFences(device_,1,&fence_,VK_TRUE,timeoutNs));collectTime();void* map=nullptr;VK(vkMapMemory(device_,pixels_.memory,0,pixels_.bytes,0,&map));const auto* data=static_cast<const uint8_t*>(map);const bool visible=visibleScene(data,extent_.width,extent_.height);const bool depth=gallery_||greenCenter(data,extent_.width,extent_.height,colorFormat_==VK_FORMAT_B8G8R8A8_SRGB||colorFormat_==VK_FORMAT_B8G8R8A8_UNORM);centerGreen_=data[(size_t(extent_.height/2)*extent_.width+extent_.width/2)*4+1];diagnosticPixels_.assign(data,data+size_t(pixels_.bytes));pixelHash_=14695981039346656037ull;for(size_t i=0;i<size_t(pixels_.bytes);++i){pixelHash_^=data[i];pixelHash_*=1099511628211ull;}vkUnmapMemory(device_,pixels_.memory);if(!editor_||presented_==0)require(visible,"Vulkan diagnostic image is blank or lacks composed geometry");require(depth,"Depth probe failed: expected near green geometry to hide far red geometry");}
        if(result!=VK_ERROR_OUT_OF_DATE_KHR){++presented_;if(editor_){editor_->presented(presented_);++editorFpsFrames_;}return true;}return false;
    }
    uint32_t frames()const{return presented_;}uint32_t generations()const{return generations_;}VkExtent2D extent()const{return extent_;}uint32_t errors()const{return errors_.load();}
    void shutdown()noexcept{
        if(device_){(void)vkDeviceWaitIdle(device_);if(pool_)(void)vkResetCommandPool(device_,pool_,0);freeSwapchain();freeMaterialResources();freeBuffer(vertices_);freeBuffer(indices_);freeBuffer(overlayBuffer_);if(timestamps_)vkDestroyQueryPool(device_,timestamps_,nullptr);timestamps_=VK_NULL_HANDLE;if(available_)vkDestroySemaphore(device_,available_,nullptr);if(fence_)vkDestroyFence(device_,fence_,nullptr);if(pool_)vkDestroyCommandPool(device_,pool_,nullptr);vkDestroyDevice(device_,nullptr);device_=VK_NULL_HANDLE;}
        if(surface_){vkDestroySurfaceKHR(instance_,surface_,nullptr);surface_=VK_NULL_HANDLE;}
        if(messenger_){auto destroy=reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance_,"vkDestroyDebugUtilsMessengerEXT"));if(destroy)destroy(instance_,messenger_,nullptr);messenger_=VK_NULL_HANDLE;}
        if(instance_){vkDestroyInstance(instance_,nullptr);instance_=VK_NULL_HANDLE;}
    }
};
}
