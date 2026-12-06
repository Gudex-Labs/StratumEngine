// Included in gpu::Preview only for the Vulkan editor bridge. Reuse the native
// offscreen HDR/depth targets, texture uploads, fences and post-processing.
struct MxBinding {
    const SpvReflectDescriptorBinding* reflected{};
    VkShaderStageFlags stage{};
    Buffer uniform;
};
struct MxPipeline {
    std::string vertex,fragment;
    std::unique_ptr<mxvk::Reflection> vertexInfo,fragmentInfo;
    std::vector<MxBinding> bindings;
    VkDescriptorSetLayout setLayout{};VkPipelineLayout layout{};VkDescriptorPool pool{};
    VkDescriptorSet set{};VkPipeline pipeline{},mirrored{},maskShadow{};
    StratumMxRenderState render{};
    bool sceneLighting{};
};
std::unique_ptr<MxPipeline> mxPipeline_;
Buffer mxVertices_,mxIndices_;
std::vector<MxPreviewVertex> mxVertexData_;
std::vector<uint32_t> mxIndexData_;
bool mxRendering_=false;
void freeMxPipeline(MxPipeline& p) noexcept {
    if(p.pipeline)vkDestroyPipeline(device_,p.pipeline,nullptr);
    if(p.mirrored)vkDestroyPipeline(device_,p.mirrored,nullptr);
    if(p.maskShadow)vkDestroyPipeline(device_,p.maskShadow,nullptr);
    if(p.pool)vkDestroyDescriptorPool(device_,p.pool,nullptr);
    if(p.layout)vkDestroyPipelineLayout(device_,p.layout,nullptr);
    if(p.setLayout)vkDestroyDescriptorSetLayout(device_,p.setLayout,nullptr);
    for(auto& binding:p.bindings)freeBuffer(binding.uniform);
}
void freeMx() noexcept {
    if(mxPipeline_){freeMxPipeline(*mxPipeline_);mxPipeline_.reset();}
    freeBuffer(mxVertices_);freeBuffer(mxIndices_);mxVertexData_.clear();mxIndexData_.clear();mxRendering_=false;
}
VkShaderModule mxShader(const std::vector<uint32_t>& words){
    auto info=vkinfo<VkShaderModuleCreateInfo>(VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO);info.codeSize=words.size()*4;info.pCode=words.data();VkShaderModule module{};VK(vkCreateShaderModule(device_,&info,nullptr,&module));return module;
}
std::unique_ptr<MxPipeline> buildMxPipeline(const std::string& vertex,const std::string& fragment,StratumMxRenderState state,bool previewResources=true){
    auto p=std::make_unique<MxPipeline>();p->vertex=vertex;p->fragment=fragment;p->render=state;
    VkShaderModule vs{},fs{},shadowVs{},shadowFs{};
    try{
        const auto v=mxvk::compile(vertex,shaderc_vertex_shader),f=mxvk::compile(fragment,shaderc_fragment_shader);
        p->vertexInfo=std::make_unique<mxvk::Reflection>(v);p->fragmentInfo=std::make_unique<mxvk::Reflection>(f);
        std::vector<VkDescriptorSetLayoutBinding> layouts;std::set<uint32_t> seen;
        uint32_t uniformCount=0,textureCount=0;
        auto collect=[&](mxvk::Reflection& reflected,VkShaderStageFlags stage){
            for(const auto* binding:reflected.bindings()){
                if(binding&&binding->set==1){
                    const bool block=binding->binding==1&&binding->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER&&binding->block.size==sizeof(LightingUniform);
                    const bool atlas=binding->binding==2&&binding->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER&&binding->image.dim==SpvDim2D&&binding->image.arrayed;
                    require(binding->count==1&&stage==VK_SHADER_STAGE_FRAGMENT_BIT&&(block||atlas),"Unsupported MaterialX scene lighting descriptor");
                    p->sceneLighting=true;
                    continue;
                }
                require(binding&&binding->set==0&&binding->count==1&&binding->binding<64&&seen.insert(binding->binding).second,"Unsupported MaterialX descriptor set or duplicate binding");
                const auto type=static_cast<VkDescriptorType>(binding->descriptor_type);
                if(type==VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER){++uniformCount;const auto bytes=std::max(binding->block.size,binding->block.padded_size);require(bytes>0&&bytes<=65536&&bytes<=properties_.limits.maxUniformBufferRange,"MaterialX uniform size exceeds device limit");}
                else if(type==VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER){
                    require(stage==VK_SHADER_STAGE_FRAGMENT_BIT&&binding->image.dim==SpvDim2D&&!binding->image.arrayed&&!binding->image.ms,"MaterialX preview supports fragment 2D image samplers only");++textureCount;
                }else throw std::runtime_error("Unsupported MaterialX SPIR-V resource type");
                layouts.push_back({binding->binding,type,1,stage,nullptr});p->bindings.push_back({binding,stage,{}});
            }
        };
        collect(*p->vertexInfo,VK_SHADER_STAGE_VERTEX_BIT);collect(*p->fragmentInfo,VK_SHADER_STAGE_FRAGMENT_BIT);
        require(!layouts.empty()&&textureCount<=STRATUM_MX_TEXTURE_LIMIT&&textureCount<=properties_.limits.maxPerStageDescriptorSamplers&&textureCount<=properties_.limits.maxPerStageDescriptorSampledImages&&textureCount<=properties_.limits.maxDescriptorSetSampledImages&&textureCount<=properties_.limits.maxDescriptorSetSamplers&&uniformCount<=properties_.limits.maxDescriptorSetUniformBuffers&&uniformCount<=properties_.limits.maxPerStageDescriptorUniformBuffers,"MaterialX descriptor budget exceeded");
        auto dl=vkinfo<VkDescriptorSetLayoutCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO);dl.bindingCount=static_cast<uint32_t>(layouts.size());dl.pBindings=layouts.data();VK(vkCreateDescriptorSetLayout(device_,&dl,nullptr,&p->setLayout));
        const std::array setLayouts{p->setLayout,descriptorLayout_};
        auto pl=vkinfo<VkPipelineLayoutCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO);
        pl.setLayoutCount=p->sceneLighting?2u:1u;pl.pSetLayouts=setLayouts.data();
        const bool maskCaster=state.blend==STRATUM_MX_MASKED&&!previewResources;
        const VkPushConstantRange shadowTransform{VK_SHADER_STAGE_VERTEX_BIT,0,64};
        if(maskCaster){pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&shadowTransform;}
        VK(vkCreatePipelineLayout(device_,&pl,nullptr,&p->layout));
        if(previewResources){
        std::vector<VkDescriptorPoolSize> sizes;if(uniformCount)sizes.push_back({VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,uniformCount});if(textureCount)sizes.push_back({VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,textureCount});
        auto dp=vkinfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);dp.maxSets=1;dp.poolSizeCount=static_cast<uint32_t>(sizes.size());dp.pPoolSizes=sizes.data();VK(vkCreateDescriptorPool(device_,&dp,nullptr,&p->pool));
        auto da=vkinfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);da.descriptorPool=p->pool;da.descriptorSetCount=1;da.pSetLayouts=&p->setLayout;VK(vkAllocateDescriptorSets(device_,&da,&p->set));
        for(auto& b:p->bindings)if(b.reflected->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER){
            createBuffer(b.uniform,std::max(b.reflected->block.size,b.reflected->block.padded_size),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        }
        }
        struct Attribute {std::string_view name;VkFormat format;uint32_t offset;};
        constexpr Attribute allowed[]{
            {"i_position",VK_FORMAT_R32G32B32_SFLOAT,offsetof(MxPreviewVertex,base)+offsetof(Vertex,position)},
            {"i_normal",VK_FORMAT_R32G32B32_SFLOAT,offsetof(MxPreviewVertex,base)+offsetof(Vertex,normal)},
            {"i_texcoord_0",VK_FORMAT_R32G32_SFLOAT,offsetof(MxPreviewVertex,base)+offsetof(Vertex,uv)},
            {"i_color_0",VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(MxPreviewVertex,base)+offsetof(Vertex,color)},
            {"i_tangent",VK_FORMAT_R32G32B32_SFLOAT,offsetof(MxPreviewVertex,tangent)},
            {"i_bitangent",VK_FORMAT_R32G32B32_SFLOAT,offsetof(MxPreviewVertex,bitangent)}};
        std::vector<VkVertexInputAttributeDescription> attrs;std::set<uint32_t> locations;bool position=false;
        for(const auto* input:p->vertexInfo->inputs()){
            if(input->decoration_flags&SPV_REFLECT_DECORATION_BUILT_IN)continue;
            const auto name=mxvk::name(input->name);const auto found=std::ranges::find(allowed,name,&Attribute::name);
            require(found!=std::end(allowed)&&input->location<properties_.limits.maxVertexInputAttributes&&locations.insert(input->location).second&&static_cast<VkFormat>(input->format)==found->format,"Unsupported MaterialX Vulkan vertex input");
            attrs.push_back({input->location,0,found->format,found->offset});position|=name=="i_position";
        }require(position,"MaterialX Vulkan position stream missing");
        vs=mxShader(v);fs=mxShader(f);
        std::array<VkPipelineShaderStageCreateInfo,2> stages{vkinfo<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO),vkinfo<VkPipelineShaderStageCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO)};
        stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vs;stages[0].pName="main";stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fs;stages[1].pName="main";
        VkVertexInputBindingDescription binding{0,sizeof(MxPreviewVertex),VK_VERTEX_INPUT_RATE_VERTEX};
        auto vi=vkinfo<VkPipelineVertexInputStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO);vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&binding;vi.vertexAttributeDescriptionCount=static_cast<uint32_t>(attrs.size());vi.pVertexAttributeDescriptions=attrs.data();
        auto ia=vkinfo<VkPipelineInputAssemblyStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO);ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        auto viewport=vkinfo<VkPipelineViewportStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO);viewport.viewportCount=1;viewport.scissorCount=1;
        auto raster=vkinfo<VkPipelineRasterizationStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO);raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=state.two_sided?VK_CULL_MODE_NONE:VK_CULL_MODE_BACK_BIT;raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;raster.lineWidth=1;
        auto ms=vkinfo<VkPipelineMultisampleStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO);ms.rasterizationSamples=samples_;
        auto depth=vkinfo<VkPipelineDepthStencilStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO);depth.depthTestEnable=VK_TRUE;depth.depthWriteEnable=mxpass::blended(state.blend)?VK_FALSE:VK_TRUE;depth.depthCompareOp=VK_COMPARE_OP_LESS;depth.maxDepthBounds=1;
        VkPipelineColorBlendAttachmentState blend{};blend.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
        if(mxpass::blended(state.blend)){
            blend.blendEnable=VK_TRUE;blend.srcColorBlendFactor=VK_BLEND_FACTOR_ONE;
            blend.dstColorBlendFactor=state.blend==STRATUM_MX_ADDITIVE?VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.colorBlendOp=blend.alphaBlendOp=VK_BLEND_OP_ADD;
            blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        }
        auto cb=vkinfo<VkPipelineColorBlendStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO);cb.attachmentCount=1;cb.pAttachments=&blend;
        const std::array<VkDynamicState,2> dynamic{VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};auto ds=vkinfo<VkPipelineDynamicStateCreateInfo>(VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO);ds.dynamicStateCount=static_cast<uint32_t>(dynamic.size());ds.pDynamicStates=dynamic.data();
        auto ci=vkinfo<VkGraphicsPipelineCreateInfo>(VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO);ci.stageCount=2;ci.pStages=stages.data();ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&viewport;ci.pRasterizationState=&raster;ci.pMultisampleState=&ms;ci.pDepthStencilState=&depth;ci.pColorBlendState=&cb;ci.pDynamicState=&ds;ci.layout=p->layout;ci.renderPass=pass_;
        VK(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&p->pipeline));
        if(!state.two_sided&&!previewResources){
            raster.frontFace=VK_FRONT_FACE_CLOCKWISE;
            VK(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&p->mirrored));
        }
        if(maskCaster){
            auto maskVertex=vertex,maskFragment=fragment;
            const std::string_view cameraVP="u_viewProjectionMatrix * hPositionWorld";
            const auto transform=maskVertex.find(cameraVP);
            require(transform!=std::string::npos,"MaterialX cutout shadow projection changed");
            maskVertex.replace(transform,cameraVP.size(),"stratumShadowTransform.viewProjection * hPositionWorld");
            const auto version=maskVertex.find('\n'),fragmentVersion=maskFragment.find('\n');
            require(version!=std::string::npos&&fragmentVersion!=std::string::npos,"Missing MaterialX GLSL version");
            maskVertex.insert(version+1,"layout(push_constant) uniform ShadowTransform { mat4 viewProjection; } stratumShadowTransform;\n");
            maskFragment.insert(fragmentVersion+1,"#define STRATUM_MASK_SHADOW_PASS\n");
            shadowVs=mxShader(mxvk::compile(maskVertex,shaderc_vertex_shader));
            shadowFs=mxShader(mxvk::compile(maskFragment,shaderc_fragment_shader));
            stages[0].module=shadowVs;stages[1].module=shadowFs;
            raster.cullMode=VK_CULL_MODE_NONE;
            ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
            cb.attachmentCount=0;cb.pAttachments=nullptr;ci.renderPass=shadowPass_;
            VK(vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&ci,nullptr,&p->maskShadow));
            vkDestroyShaderModule(device_,shadowVs,nullptr);vkDestroyShaderModule(device_,shadowFs,nullptr);
        }
        vkDestroyShaderModule(device_,vs,nullptr);vkDestroyShaderModule(device_,fs,nullptr);return p;
    }catch(...){if(vs)vkDestroyShaderModule(device_,vs,nullptr);if(fs)vkDestroyShaderModule(device_,fs,nullptr);if(shadowVs)vkDestroyShaderModule(device_,shadowVs,nullptr);if(shadowFs)vkDestroyShaderModule(device_,shadowFs,nullptr);freeMxPipeline(*p);throw;}
}
static bool mxPipelineState(const MxPipeline& pipeline,StratumMxRenderState render){
    return pipeline.render.blend==render.blend&&pipeline.render.two_sided==render.two_sided;
}
void updateMxResources(const mxvk::Json& report,const MxCapture& draw){
    auto& p=*mxPipeline_;const auto& vk=report.at("vulkan");
    std::map<uint32_t,std::shared_ptr<const TextureImage>> textures;
    for(const auto& b:p.bindings){const auto& stage=vk.at(b.stage==VK_SHADER_STAGE_VERTEX_BIT?"vertexInterface":"fragmentInterface");
        if(b.uniform.handle){
            const auto data=mxvk::uniformBytes(b.reflected->block,stage,draw);require(data.size()==b.uniform.bytes,"MaterialX uniform size changed");
            void* mapped=nullptr;VK(vkMapMemory(device_,b.uniform.memory,0,b.uniform.bytes,0,&mapped));std::memcpy(mapped,data.data(),data.size());vkUnmapMemory(device_,b.uniform.memory);
        }else textures.emplace(b.reflected->binding,mxvk::imageFor(report,stage,mxvk::name(b.reflected->name),draw));
    }
    std::set<std::shared_ptr<const TextureImage>> used{whiteTexture};for(const auto& [slot,image]:textures){(void)slot;used.insert(image);}
    for(auto it=sampledImages_.begin();it!=sampledImages_.end();){if(used.contains(it->first)){++it;continue;}freeSampledImage(it->second);it=sampledImages_.erase(it);}
    for(const auto& image:used){auto [it,inserted]=sampledImages_.try_emplace(image);if(inserted){try{uploadImage(it->second,*image);}catch(...){sampledImages_.erase(it);throw;}}}
    for(auto& b:p.bindings){auto write=vkinfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);write.dstSet=p.set;write.dstBinding=b.reflected->binding;write.descriptorCount=1;write.descriptorType=static_cast<VkDescriptorType>(b.reflected->descriptor_type);
        VkDescriptorBufferInfo buffer{};VkDescriptorImageInfo image{};
        if(b.uniform.handle){buffer={b.uniform.handle,0,b.uniform.bytes};write.pBufferInfo=&buffer;}
        else {const auto& sampled=sampledImages_.at(textures.at(b.reflected->binding));image={sampled.sampler,sampled.target.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};write.pImageInfo=&image;}
        vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
    }
    // The capture is reused across camera-only changes; upload geometry only when needed.
    if(mxVertexData_.size()!=draw.vertices.size()||std::memcmp(mxVertexData_.data(),draw.vertices.data(),draw.vertices.size()*sizeof(MxPreviewVertex))!=0||mxIndexData_!=draw.indices){
        freeBuffer(mxVertices_);freeBuffer(mxIndices_);
        upload(mxVertices_,draw.vertices.size()*sizeof(MxPreviewVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,draw.vertices.data());
        upload(mxIndices_,draw.indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_ACCESS_INDEX_READ_BIT,draw.indices.data());
        mxVertexData_=draw.vertices;mxIndexData_=draw.indices;
    }
}
void recordMx(){
    const auto& p=*mxPipeline_;const VkDeviceSize zero=0;
    vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,p.pipeline);
    vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,p.layout,0,1,&p.set,0,nullptr);
    if(p.sceneLighting)vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,p.layout,1,1,&descriptor_,0,nullptr);
    vkCmdBindVertexBuffers(cmd_,0,1,&mxVertices_.handle,&zero);vkCmdBindIndexBuffer(cmd_,mxIndices_.handle,0,VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd_,static_cast<uint32_t>(mxIndexData_.size()),1,0,0,0);
}

// Mixed scene path. Shader/Pipeline is shared by source; uniform buffers and
// descriptor sets belong to individual draws (even if source is identical).
struct MxSceneInstance {
    MxPipeline* program{};
    VkDescriptorPool pool{};VkDescriptorSet set{};
    std::vector<Buffer> uniforms;
    Buffer vertices,indices;
    uint32_t count{};
};
std::vector<std::unique_ptr<MxPipeline>> mxScenePipelines_;
std::vector<MxSceneInstance> mxSceneInstances_;
bool mxSceneDirty_=true;
uint64_t mxSceneCompiles_=0;
uint32_t mxSceneExecuted_=0,mxSceneFailed_=0;
void freeMxSceneInstance(MxSceneInstance& instance) noexcept {
    if(instance.pool)vkDestroyDescriptorPool(device_,instance.pool,nullptr);
    for(auto& buffer:instance.uniforms)freeBuffer(buffer);
    freeBuffer(instance.vertices);freeBuffer(instance.indices);instance={};
}
void freeMxScene() noexcept {
    for(auto& instance:mxSceneInstances_)freeMxSceneInstance(instance);
    mxSceneInstances_.clear();
    for(auto& pipeline:mxScenePipelines_)freeMxPipeline(*pipeline);
    mxScenePipelines_.clear();mxSceneDirty_=true;mxSceneExecuted_=mxSceneFailed_=0;
}
MxPipeline* sceneMxProgram(const mxvk::Json& report,StratumMxRenderState render){
    const auto& vk=report.at("vulkan");const auto vertex=vk.at("vertex").get<std::string>(),fragment=vk.at("fragment").get<std::string>();
    for(auto& p:mxScenePipelines_)if(p->vertex==vertex&&p->fragment==fragment&&mxPipelineState(*p,render))return p.get();
    require(mxScenePipelines_.size()<64,"MaterialX scene pipeline budget exceeded");
    auto p=buildMxPipeline(vertex,fragment,render,false);auto* result=p.get();
    try{mxScenePipelines_.push_back(std::move(p));}catch(...){if(p)freeMxPipeline(*p);throw;}
    ++mxSceneCompiles_;return result;
}
void updateSceneMxUniforms(MxSceneInstance& instance,const MxSceneDraw& packet){
    // externalFrame updates the camera even when the geometry submission is cached.
    // Pass a lightweight view instead of copying all captured geometry each frame.
    MxCapture pose;pose.model=packet.draw.model;pose.vp=batch_.vp;pose.eye=batch_.cameraEye;pose.light=batch_.sun;
    pose.environment=packet.draw.environment;
    pose.render=packet.draw.render;
    const auto& vk=packet.report->at("vulkan");
    for(size_t i=0;i<instance.uniforms.size();++i){auto& buffer=instance.uniforms[i];if(!buffer.handle)continue;
        const auto& b=instance.program->bindings[i];const auto& stage=vk.at(b.stage==VK_SHADER_STAGE_VERTEX_BIT?"vertexInterface":"fragmentInterface");
        const auto data=mxvk::uniformBytes(b.reflected->block,stage,pose);require(data.size()==buffer.bytes,"MaterialX scene uniform size changed");
        void* mapped=nullptr;VK(vkMapMemory(device_,buffer.memory,0,buffer.bytes,0,&mapped));std::memcpy(mapped,data.data(),data.size());vkUnmapMemory(device_,buffer.memory);
    }
}
void createSceneMxInstance(MxSceneInstance& instance,const MxSceneDraw& packet){
    auto* p=sceneMxProgram(*packet.report,packet.draw.render);instance.program=p;
    uint32_t uniformCount=0,textureCount=0;
    for(const auto& binding:p->bindings){if(binding.reflected->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER)++uniformCount;else ++textureCount;}
    std::vector<VkDescriptorPoolSize> sizes;if(uniformCount)sizes.push_back({VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,uniformCount});if(textureCount)sizes.push_back({VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,textureCount});
    auto dp=vkinfo<VkDescriptorPoolCreateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO);dp.maxSets=1;dp.poolSizeCount=static_cast<uint32_t>(sizes.size());dp.pPoolSizes=sizes.data();VK(vkCreateDescriptorPool(device_,&dp,nullptr,&instance.pool));
    auto da=vkinfo<VkDescriptorSetAllocateInfo>(VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO);da.descriptorPool=instance.pool;da.descriptorSetCount=1;da.pSetLayouts=&p->setLayout;VK(vkAllocateDescriptorSets(device_,&da,&instance.set));
    instance.uniforms.resize(p->bindings.size());const auto& vk=packet.report->at("vulkan");
    for(size_t i=0;i<p->bindings.size();++i){const auto& b=p->bindings[i];auto write=vkinfo<VkWriteDescriptorSet>(VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET);write.dstSet=instance.set;write.dstBinding=b.reflected->binding;write.descriptorCount=1;write.descriptorType=static_cast<VkDescriptorType>(b.reflected->descriptor_type);
        VkDescriptorBufferInfo buffer{};VkDescriptorImageInfo image{};
        if(b.reflected->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER){auto& storage=instance.uniforms[i];createBuffer(storage,std::max(b.reflected->block.size,b.reflected->block.padded_size),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);buffer={storage.handle,0,storage.bytes};write.pBufferInfo=&buffer;}
        else{const auto& stage=vk.at(b.stage==VK_SHADER_STAGE_VERTEX_BIT?"vertexInterface":"fragmentInterface");const auto resource=mxvk::imageFor(*packet.report,stage,mxvk::name(b.reflected->name),packet.draw);
            const auto& sampled=sampledImages_.at(resource);image={sampled.sampler,sampled.target.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};write.pImageInfo=&image;}
        vkUpdateDescriptorSets(device_,1,&write,0,nullptr);
    }
    const auto& draw=packet.draw;
    upload(instance.vertices,draw.vertices.size()*sizeof(MxPreviewVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,draw.vertices.data());
    upload(instance.indices,draw.indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,VK_ACCESS_INDEX_READ_BIT,draw.indices.data());instance.count=static_cast<uint32_t>(draw.indices.size());
    updateSceneMxUniforms(instance,packet);
}
void prepareSceneMx(){
    if(mxSceneDirty_){
        // Previous frame fence is complete. Reset executable command buffers
        // before releasing any resources referenced by them.
        VK(vkResetCommandPool(device_,pool_,0));
        for(auto& instance:mxSceneInstances_)freeMxSceneInstance(instance);
        mxSceneInstances_.clear();
        for(auto it=mxScenePipelines_.begin();it!=mxScenePipelines_.end();){
            const bool used=std::ranges::any_of(batch_.mxDraws,[&](const auto& packet){const auto& vk=packet.report->at("vulkan");return vk.at("vertex")==(*it)->vertex&&vk.at("fragment")==(*it)->fragment&&mxPipelineState(**it,packet.draw.render);});
            if(used){++it;continue;}freeMxPipeline(**it);it=mxScenePipelines_.erase(it);
        }
        mxSceneInstances_.resize(batch_.mxDraws.size());
        for(size_t i=0;i<batch_.mxDraws.size();++i){auto& instance=mxSceneInstances_[i];try{createSceneMxInstance(instance,batch_.mxDraws[i]);}
            catch(const std::exception& ex){freeMxSceneInstance(instance);std::cerr<<"MaterialX Vulkan scene draw "<<i<<": "<<ex.what()<<'\n';}}
        mxSceneDirty_=false;
    }else{
        for(size_t i=0;i<mxSceneInstances_.size();++i){auto& instance=mxSceneInstances_[i];if(!instance.program)continue;
            try{updateSceneMxUniforms(instance,batch_.mxDraws[i]);}catch(const std::exception& ex){freeMxSceneInstance(instance);std::cerr<<"MaterialX Vulkan scene uniforms: "<<ex.what()<<'\n';}}
    }
    mxSceneExecuted_=0;mxSceneFailed_=batch_.mxRejected;
    for(const auto& instance:mxSceneInstances_)if(instance.program)++mxSceneExecuted_;else ++mxSceneFailed_;
}
bool recordSceneMx(int32_t index,const Mat4* shadowVP=nullptr){
    if(index<0||static_cast<size_t>(index)>=mxSceneInstances_.size())return false;
    const auto& instance=mxSceneInstances_[index];if(!instance.program)return false;
    const auto& p=*instance.program;const VkDeviceSize zero=0;
    const bool mirrored=Determinant(LinearPart(batch_.mxDraws[index].draw.model))<0;
    const auto pipeline=shadowVP?p.maskShadow:mirrored&&p.mirrored?p.mirrored:p.pipeline;
    if(!pipeline)return false;
    vkCmdBindPipeline(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,p.layout,0,1,&instance.set,0,nullptr);
    if(p.sceneLighting&&!shadowVP)vkCmdBindDescriptorSets(cmd_,VK_PIPELINE_BIND_POINT_GRAPHICS,p.layout,1,1,&descriptor_,0,nullptr);
    if(shadowVP)vkCmdPushConstants(cmd_,p.layout,VK_SHADER_STAGE_VERTEX_BIT,0,64,shadowVP->data());
    vkCmdBindVertexBuffers(cmd_,0,1,&instance.vertices.handle,&zero);vkCmdBindIndexBuffer(cmd_,instance.indices.handle,0,VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd_,instance.count,1,0,0,0);return true;
}
uint64_t sceneMxStorage()const noexcept{
    uint64_t bytes=0;for(const auto& p:mxScenePipelines_)for(const auto& b:p->bindings)bytes+=b.uniform.bytes;
    for(const auto& instance:mxSceneInstances_){bytes+=instance.vertices.bytes+instance.indices.bytes;for(const auto& b:instance.uniforms)bytes+=b.bytes;}return bytes;
}
