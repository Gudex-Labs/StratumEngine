#include "device.hpp"
#include <stratum/editor_grid_policy.hpp>
#include <stratum/materialx_environment.hpp>
#include <stratum/materialx_pass.hpp>

#include <algorithm>

namespace stratum::render {
namespace {
using namespace stratum::math;
bool finite(std::span<const float> values) noexcept {
    return std::ranges::all_of(values,[](float f){return IsFinite(f);});
}
Mat4 matrix(const float (&data)[16]) noexcept {
    std::array<float,16> values{};
    std::ranges::copy(data,values.begin());
    return Mat4(values);
}
}
void Device::reset_state() noexcept {
    gl_.BindFramebuffer(GL_FRAMEBUFFER,0);
    gl_.BindVertexArray(0);gl_.BindTextureUnit(0,0);gl_.BindTextureUnit(1,0);gl_.BindTextureUnit(2,0);gl_.BindTextureUnit(3,0);gl_.UseProgram(0);
    gl_.PolygonMode(GL_FRONT_AND_BACK,GL_FILL);gl_.FrontFace(GL_CCW);
    gl_.Disable(GL_DEPTH_TEST);gl_.Disable(GL_CULL_FACE);gl_.Disable(GL_BLEND);
    gl_.Disable(GL_SCISSOR_TEST);gl_.Disable(GL_FRAMEBUFFER_SRGB);gl_.Disable(GL_MULTISAMPLE);
    gl_.DepthMask(GL_TRUE);gl_.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
}
void Device::finish_query() noexcept {
    if(!active_query_) return;
    gl_.EndQuery(GL_TIME_ELAPSED);
    active_query_->pending=true;
    active_query_=nullptr;
}
void Device::start_query(uint64_t tag) noexcept {
    for(auto& q:timing_)if(!q.pending){q.tag=tag;active_query_=&q;gl_.BeginQuery(GL_TIME_ELAPSED,q.query.id);return;}
    ++stats_.gpu_dropped;
}
StratumResult Device::begin(const StratumRenderFrame* in) {
    if(active_) return STRATUM_WRONG_STATE;
    if(active_query_&&(!in||!prepared_||prepared_tag_!=in->tag))finish_query();
    struct Guard {Device& d;bool ok{};~Guard(){if(!ok)d.finish_query();}} guard{*this};
    if(!in || in->size!=sizeof(*in) || !finite(in->view_projection) || !finite(in->eye) ||
       !finite(in->clear) || !finite(in->light)) return STRATUM_INVALID;
    const auto light=TryNormalize(Vec3{in->light[0],in->light[1],in->light[2]});
    if(!light) return STRATUM_INVALID;
    auto* target=targets_.get(in->target);
    if(!target) return STRATUM_NOT_FOUND;
    const uint32_t samples=choose_samples(*target,pipeline_.aa);
    if(samples>1 && target->msaa.samples!=samples) {
        auto replacement=make_multisample(target->width,target->height,samples);
        if(!replacement)return STRATUM_FAILED;
        target->msaa=std::move(*replacement);
    } else if(samples==1 && target->msaa.samples) target->msaa=MultisampleTarget{};
    const uint32_t aa=samples>1?samples:(pipeline_.aa==STRATUM_AA_OFF?STRATUM_AA_OFF:STRATUM_AA_FXAA);
    last_pipeline_={sizeof(last_pipeline_),pipeline_.aa,aa,samples,pipeline_.exposure_ev};
    if(!prepared_||prepared_tag_!=in->tag)lighting_info_={sizeof(lighting_info_),0,0,0,0};
    active_=target;
    frame_=*in;
    frame_.light[0]=light->x;frame_.light[1]=light->y;frame_.light[2]=light->z;
    stats_.draws=stats_.triangles=stats_.lines=0;
    if(!active_query_ && !(prepared_&&prepared_tag_==in->tag&&lighting_info_.shadow_size))start_query(in->tag);

    gl_.BindFramebuffer(GL_FRAMEBUFFER,samples>1?active_->msaa.frame.id:active_->frame.id);
    gl_.Viewport(0,0,static_cast<GLsizei>(active_->width),static_cast<GLsizei>(active_->height));
    gl_.Disable(GL_SCISSOR_TEST);gl_.Disable(GL_BLEND);gl_.Disable(GL_DITHER);gl_.Disable(GL_STENCIL_TEST);
    gl_.Disable(GL_FRAMEBUFFER_SRGB);
    if(samples>1)gl_.Enable(GL_MULTISAMPLE);else gl_.Disable(GL_MULTISAMPLE);
    gl_.Enable(GL_DEPTH_TEST);gl_.Enable(GL_CULL_FACE);
    gl_.DepthFunc(GL_LESS);gl_.DepthMask(GL_TRUE);gl_.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    gl_.CullFace(GL_BACK);gl_.FrontFace(GL_CCW);gl_.PolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    constexpr GLfloat depth=1;
    gl_.ClearBufferfv(GL_COLOR,0,frame_.clear);
    gl_.ClearBufferfv(GL_DEPTH,0,&depth);
    if(lighting_info_.sky){
        gl_.Disable(GL_DEPTH_TEST);gl_.DepthMask(GL_FALSE);gl_.Disable(GL_CULL_FACE);
        gl_.UseProgram(sky_program_.id);gl_.BindVertexArray(empty_vao_.id);
        gl_.ProgramUniformMatrix4fv(sky_program_.id,sky_vp_,1,GL_FALSE,sky_inverse_vp_.data());
        gl_.ProgramUniform3fv(sky_program_.id,sky_light_,1,frame_.light);
        gl_.DrawArrays(GL_TRIANGLES,0,3);++stats_.draws;
        gl_.DepthMask(GL_TRUE);gl_.Enable(GL_DEPTH_TEST);gl_.Enable(GL_CULL_FACE);
    }
    guard.ok=true;return STRATUM_OK;
}
StratumResult Device::draw(const StratumDraw* d) {
    if(!active_) return STRATUM_WRONG_STATE;
    if(!d || d->size!=sizeof(*d) || d->mode<STRATUM_LIT || d->mode>STRATUM_DEPTH ||
       !finite(d->tint) || !IsFinite(d->specular) || d->specular<0 || d->specular>1 ||
       !IsFinite(d->shininess) || d->shininess<1 || d->shininess>256) return STRATUM_INVALID;
    const auto* mesh=meshes_.get(d->mesh);
    const auto* tex=d->texture?textures_.get(d->texture):nullptr;
    const auto* program=d->program?programs_.get(d->program):&material_;
    if(!mesh || (d->texture&&!tex) || !program) return STRATUM_NOT_FOUND;
    if(program->materialx)return STRATUM_INVALID;
    const auto model=matrix(d->model);
    if(!IsAffine(model)) return STRATUM_INVALID;
    auto normal=Mat3::Identity();
    const bool lines=mesh->primitive==GL_LINES,lit=!lines&&d->mode==STRATUM_LIT;
    if(lit||(!lines&&d->mode==STRATUM_NORMALS)||(tex&&program->world_mapping)){
        const auto n=TryNormalMatrix(model);
        if(!n) return STRATUM_INVALID;
        normal=*n;
    }
    if(stats_.draws==UINT32_MAX || (lines?stats_.lines:stats_.triangles)>
       UINT32_MAX-static_cast<uint32_t>(mesh->count/(lines?2:3))) return STRATUM_INVALID;
    const auto p=program->name.id;
    gl_.UseProgram(p);
    gl_.ProgramUniformMatrix4fv(p,program->vp,1,GL_FALSE,frame_.view_projection);
    gl_.ProgramUniformMatrix4fv(p,program->model,1,GL_FALSE,d->model);
    gl_.ProgramUniformMatrix3fv(p,program->normal,1,GL_FALSE,normal.data());
    gl_.ProgramUniform3fv(p,program->eye,1,frame_.eye);gl_.ProgramUniform3fv(p,program->light,1,frame_.light);
    gl_.ProgramUniform4fv(p,program->tint,1,d->tint);
    gl_.ProgramUniform1f(p,program->specular,d->specular);gl_.ProgramUniform1f(p,program->shininess,d->shininess);
    gl_.ProgramUniform1i(p,program->colored,mesh->color?1:0);gl_.ProgramUniform1i(p,program->lit,lit?1:!lines&&d->mode==STRATUM_NORMALS?2:!lines&&d->mode==STRATUM_DEPTH?3:0);
    gl_.ProgramUniform1i(p,program->textured,tex?1:0);
    if(program->preview>=0)gl_.ProgramUniform1i(p,program->preview,lighting_info_.enabled?1:0);
    if(program->shadow>=0)gl_.ProgramUniform1i(p,program->shadow,lighting_info_.shadow_size?1:0);
    if(program->light_vp>=0)gl_.ProgramUniformMatrix4fv(p,program->light_vp,1,GL_FALSE,light_vps_.data());
    const auto cascades=lighting_info_.shadow_size?cascade_count_:0u;
    if(program->cascade_count>=0)gl_.ProgramUniform1i(p,program->cascade_count,static_cast<GLint>(cascades));
    if(program->cascade_vp>=0)gl_.ProgramUniformMatrix4fv(p,program->cascade_vp,3,GL_FALSE,light_vps_.data());
    if(program->cascade_params>=0)gl_.ProgramUniform4fv(p,program->cascade_params,3,cascade_params_.data());
    if(program->shadow_forward>=0)gl_.ProgramUniform3fv(p,program->shadow_forward,1,shadow_forward_.data());
    for(uint32_t i=0;i<3;++i)gl_.BindTextureUnit(1+i,i<cascades?shadow_depths_[i].id:0);
    gl_.BindTextureUnit(0,tex?tex->name.id:0);gl_.BindVertexArray(mesh->vao.id);
    if(lines) gl_.Disable(GL_CULL_FACE);
    else gl_.Enable(GL_CULL_FACE);
    gl_.DepthMask(lines?GL_FALSE:GL_TRUE);
    gl_.FrontFace(Determinant(LinearPart(model))<0?GL_CW:GL_CCW);
    gl_.PolygonMode(GL_FRONT_AND_BACK,!lines&&d->mode==STRATUM_WIREFRAME?GL_LINE:GL_FILL);
    if(mesh->indices) gl_.DrawElements(mesh->primitive,mesh->count,GL_UNSIGNED_INT,nullptr);
    else gl_.DrawArrays(mesh->primitive,0,mesh->count);
    ++stats_.draws;
    if(lines) stats_.lines+=static_cast<uint32_t>(mesh->count/2);
    else stats_.triangles+=static_cast<uint32_t>(mesh->count/3);
    return STRATUM_OK;
}
StratumResult Device::mx_draw(const StratumMxDraw* packet) {
    if(!active_)return STRATUM_WRONG_STATE;
    if(!packet||!mxpass::drawSize(packet->base.size))return STRATUM_INVALID;
    return mx_submit(*packet,frame_,false);
}
StratumResult Device::mx_prepare_shadow(const StratumMxDraw* draws,uint32_t count){
    if(active_)return STRATUM_WRONG_STATE;
    masked_casters_.clear();
    if(count>1024||(count&&!draws))return STRATUM_INVALID;
    if(!count)return STRATUM_OK;
    for(uint32_t i=0;i<count;++i)
        if(draws[i].base.size!=sizeof(StratumMxDraw)||draws[i].render.blend!=STRATUM_MX_MASKED)return STRATUM_INVALID;
    masked_casters_.assign(draws,draws+count);
    return STRATUM_OK;
}
StratumResult Device::mx_submit(const StratumMxDraw& packet,const StratumRenderFrame& view,bool shadow) {
    const auto& d=packet.base;
    if(d.mode!=STRATUM_LIT||d.texture||packet.texture_count>STRATUM_MX_TEXTURE_LIMIT)return STRATUM_INVALID;
    const auto env=d.size!=offsetof(StratumMxDraw,environment)&&packet.environment.samples?packet.environment:mxenv::defaults;
    const auto state=mxpass::render(packet);
    if(!mxenv::valid(env)||!mxpass::valid(state))return STRATUM_INVALID;
    const auto* mesh=meshes_.get(d.mesh);const auto* program=programs_.get(d.program);
    if(!mesh||!program||!mesh->materialx||!program->materialx||program->mx_texture_count!=packet.texture_count)return STRATUM_INVALID;
    std::array<GLuint,STRATUM_MX_TEXTURE_LIMIT> textureNames{};
    for(uint32_t i=0;i<packet.texture_count;++i){auto* t=textures_.get(packet.textures[i]);if(!t)return STRATUM_NOT_FOUND;textureNames[i]=t->name.id;}
    const auto model=matrix(d.model);if(!IsAffine(model))return STRATUM_INVALID;
    const auto n=TryNormalMatrix(model);if(!n)return STRATUM_INVALID;
    const auto normal4=FromLinear(*n);const auto p=program->name.id;
    if(!shadow&&(stats_.draws==UINT32_MAX||stats_.triangles>UINT32_MAX-static_cast<uint32_t>(mesh->count/3)))return STRATUM_INVALID;
    gl_.UseProgram(p);
    gl_.ProgramUniformMatrix4fv(p,program->vp,1,GL_FALSE,view.view_projection);
    gl_.ProgramUniformMatrix4fv(p,program->model,1,GL_FALSE,d.model);
    gl_.ProgramUniformMatrix4fv(p,program->normal,1,GL_FALSE,normal4.data());
    gl_.ProgramUniform3fv(p,program->eye,1,view.eye);
    const auto sun=TryNormalize(Vec3{view.light[0],view.light[1],view.light[2]});if(!sun)return STRATUM_INVALID;
    const float direction[]{-sun->x,-sun->y,-sun->z},white[]{1,1,1};
    gl_.ProgramUniform1i(p,program->mx_light_count,1);gl_.ProgramUniform1i(p,program->mx_light_type,1);
    gl_.ProgramUniform3fv(p,program->mx_light_direction,1,direction);gl_.ProgramUniform3fv(p,program->mx_light_color,1,white);
    gl_.ProgramUniform1f(p,program->mx_light_intensity,2.f);
    const auto envMatrix=stratum::mxenv::matrix(env);
    gl_.ProgramUniformMatrix4fv(p,program->mx_env_matrix,1,GL_FALSE,envMatrix.data());
    gl_.ProgramUniform1i(p,program->mx_env_mips,static_cast<GLint>(env.radiance_mips));
    gl_.ProgramUniform1i(p,program->mx_env_samples,static_cast<GLint>(env.samples));
    gl_.ProgramUniform1f(p,program->mx_env_intensity,env.intensity);
    gl_.ProgramUniform1f(p,program->mx_cutoff,state.blend==STRATUM_MX_MASKED?state.cutoff:0.f);
    for(uint32_t i=0;i<packet.texture_count;++i)gl_.BindTextureUnit(i,textureNames[i]);
    if(program->cascade_count>=0){
        const auto cascades=!shadow&&lighting_info_.shadow_size?cascade_count_:0u;
        gl_.ProgramUniform1i(p,program->cascade_count,static_cast<GLint>(cascades));
        gl_.ProgramUniformMatrix4fv(p,program->cascade_vp,3,GL_FALSE,light_vps_.data());
        gl_.ProgramUniform4fv(p,program->cascade_params,3,cascade_params_.data());
        gl_.ProgramUniform3fv(p,program->shadow_forward,1,shadow_forward_.data());
        for(uint32_t i=0;i<3;++i)gl_.BindTextureUnit(packet.texture_count+i,i<cascades?shadow_depths_[i].id:0);
    }
    const bool blend=mxpass::blended(state.blend);
    gl_.BindVertexArray(mesh->vao.id);
    if(shadow||state.two_sided)gl_.Disable(GL_CULL_FACE);else gl_.Enable(GL_CULL_FACE);
    gl_.DepthMask(blend?GL_FALSE:GL_TRUE);
    if(blend){gl_.Enable(GL_BLEND);gl_.BlendFuncSeparate(GL_ONE,state.blend==STRATUM_MX_ADDITIVE?GL_ONE:GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);}
    else gl_.Disable(GL_BLEND);
    gl_.FrontFace(Determinant(LinearPart(model))<0?GL_CW:GL_CCW);gl_.PolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    if(mesh->indices)gl_.DrawElements(mesh->primitive,mesh->count,GL_UNSIGNED_INT,nullptr);
    else gl_.DrawArrays(mesh->primitive,0,mesh->count);
    for(uint32_t i=0;i<packet.texture_count;++i)gl_.BindTextureUnit(i,0);
    if(program->cascade_count>=0)for(uint32_t i=0;i<3;++i)gl_.BindTextureUnit(packet.texture_count+i,0);
    if(blend){gl_.Disable(GL_BLEND);gl_.DepthMask(GL_TRUE);}
    if(!shadow){++stats_.draws;stats_.triangles+=static_cast<uint32_t>(mesh->count/3);}
    return check("Draw MaterialX ShaderGen")?STRATUM_OK:STRATUM_FAILED;
}
StratumResult Device::editor_grid(const StratumEditorGridDesc* desc) {
    if(!active_)return STRATUM_WRONG_STATE;
    if(!stratum::grid::valid(desc))return STRATUM_INVALID;
    if(!grid_.id){
        auto candidate=link("grid.vert","grid.frag");
        constexpr std::array names{"uVP","uPlane","uStep","uOrtho","uRenderScale"};
        for(size_t i=0;i<names.size();++i){
            grid_uniforms_[i]=gl_.GetUniformLocation(candidate.id,names[i]);
            if(grid_uniforms_[i]<0)return STRATUM_FAILED;
        }
        grid_=std::move(candidate);
    }
    const auto program=grid_.id;
    gl_.UseProgram(program);
    gl_.ProgramUniformMatrix4fv(program,grid_uniforms_[0],1,GL_FALSE,frame_.view_projection);
    gl_.ProgramUniform1i(program,grid_uniforms_[1],static_cast<GLint>(desc->plane));
    gl_.ProgramUniform1f(program,grid_uniforms_[2],desc->base_step);
    gl_.ProgramUniform1i(program,grid_uniforms_[3],static_cast<GLint>(desc->orthographic));
    gl_.ProgramUniform1f(program,grid_uniforms_[4],stratum::grid::scale(*desc));
    gl_.BindVertexArray(empty_vao_.id);
    gl_.PolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    gl_.Disable(GL_CULL_FACE);gl_.Enable(GL_DEPTH_TEST);gl_.DepthFunc(GL_LESS);gl_.DepthMask(GL_FALSE);
    gl_.Enable(GL_BLEND);gl_.BlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ZERO,GL_ONE);
    gl_.DrawArrays(GL_TRIANGLES,0,3);
    ++stats_.draws;
    // This is an editor overlay; restore the scene defaults for subsequent calls.
    gl_.Disable(GL_BLEND);gl_.DepthMask(GL_TRUE);gl_.Enable(GL_CULL_FACE);
    gl_.FrontFace(GL_CCW);gl_.BindVertexArray(0);gl_.UseProgram(0);
    return STRATUM_OK;
}
StratumResult Device::end(uint32_t w,uint32_t h) {
    if(!active_) return STRATUM_WRONG_STATE;
    if((w||h) && !ValidExtent(w,h,info_.max_texture,4)) return STRATUM_INVALID;
    reset_state();
    const auto tw=static_cast<GLsizei>(active_->width),th=static_cast<GLsizei>(active_->height);
    if(last_pipeline_.samples>1){
        // Same extent and formats; no integer picking attachment is involved.
        gl_.BlitNamedFramebuffer(active_->msaa.frame.id,active_->frame.id,0,0,tw,th,0,0,tw,th,
            GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
    }
    // Read linear HDR, write a distinct sRGB texture. Never sample the draw attachment.
    gl_.BindFramebuffer(GL_FRAMEBUFFER,active_->ldr_frame.id);
    gl_.Viewport(0,0,tw,th);gl_.Enable(GL_FRAMEBUFFER_SRGB);
    gl_.UseProgram(resolve_.id);gl_.BindVertexArray(empty_vao_.id);gl_.BindTextureUnit(0,active_->hdr.id);
    gl_.ProgramUniform1f(resolve_.id,resolve_exposure_,last_pipeline_.exposure_ev);
    gl_.ProgramUniform1i(resolve_.id,resolve_fxaa_,last_pipeline_.active_aa==STRATUM_AA_FXAA?1:0);
    gl_.ProgramUniform1i(resolve_.id,resolve_preview_,lighting_info_.enabled?1:0);
    gl_.DrawArrays(GL_TRIANGLES,0,3);
    reset_state();
    display_width_=w;display_height_=h;
    if(w){
        gl_.Viewport(0,0,static_cast<GLsizei>(w),static_cast<GLsizei>(h));
        if(info_.default_srgb) gl_.Enable(GL_FRAMEBUFFER_SRGB);
        gl_.UseProgram(present_.id);gl_.BindVertexArray(empty_vao_.id);
        gl_.BindTextureUnit(0,active_->color.id);
        gl_.DrawArrays(GL_TRIANGLES,0,3);
        reset_state();
    }
    finish_query();
    if(!w) gl_.Flush();
    active_=nullptr;prepared_=false;
    ++stats_.submitted_frames;
#ifndef NDEBUG
    if(!check("Submit frame")) return STRATUM_FAILED;
#endif
    return STRATUM_OK;
}

StratumResult Device::read(StratumRenderHandle h,uint8_t* bytes,uint64_t length) {
    if(active_) return STRATUM_WRONG_STATE;
    const auto* t=h?targets_.get(h):nullptr;
    if(h&&!t) return STRATUM_NOT_FOUND;
    const auto w=t?t->width:display_width_,height=t?t->height:display_height_;
    const auto need=uint64_t{w}*height*4;
    if(!w || !height || !bytes || length<need) return STRATUM_INVALID;
    GLint align{},row{};
    gl_.GetIntegerv(GL_PACK_ALIGNMENT,&align);gl_.GetIntegerv(GL_PACK_ROW_LENGTH,&row);
    gl_.PixelStorei(GL_PACK_ALIGNMENT,1);gl_.PixelStorei(GL_PACK_ROW_LENGTH,0);
    if(t) gl_.GetTextureImage(t->color.id,0,GL_RGBA,GL_UNSIGNED_BYTE,static_cast<GLsizei>(need),bytes);
    else gl_.ReadPixels(0,0,static_cast<GLsizei>(w),static_cast<GLsizei>(height),GL_RGBA,GL_UNSIGNED_BYTE,bytes);
    gl_.PixelStorei(GL_PACK_ALIGNMENT,align);gl_.PixelStorei(GL_PACK_ROW_LENGTH,row);
    return check("Read framebuffer")?STRATUM_OK:STRATUM_FAILED;
}
StratumResult Device::viewport_texture(StratumRenderHandle handle,uint32_t* out) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!out) return STRATUM_INVALID;
    auto* target=targets_.get(handle);
    if(!target) return STRATUM_NOT_FOUND;
    if(!target->ui_view.id){
        Name view(gl_,GL_TEXTURE);
        gl_.GenTextures(1,&view.id);
        if(!view.id) return STRATUM_FAILED;
        gl_.TextureView(view.id,GL_TEXTURE_2D,target->color.id,GL_RGBA8,0,1,0,1);
        gl_.TextureParameteri(view.id,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        gl_.TextureParameteri(view.id,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        gl_.TextureParameteri(view.id,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        gl_.TextureParameteri(view.id,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        if(!check("Create editor display-encoded texture view")) return STRATUM_FAILED;
        target->ui_view=std::move(view);
    }
    *out=target->ui_view.id;return STRATUM_OK;
}

StratumResult Device::pipeline_configure(const StratumPipelineOptions* in) {
    if(active_)return STRATUM_WRONG_STATE;
    if(!in||in->size!=sizeof(*in)||(in->aa!=STRATUM_AA_OFF&&in->aa!=STRATUM_AA_FXAA&&in->aa!=STRATUM_AA_MSAA2&&in->aa!=STRATUM_AA_MSAA4)||
       !IsFinite(in->exposure_ev)||in->exposure_ev<-4||in->exposure_ev>4)return STRATUM_INVALID;
    pipeline_=*in;return STRATUM_OK;
}
StratumResult Device::pipeline_info(StratumPipelineInfo* out) {
    if(!out||out->size!=sizeof(*out))return STRATUM_INVALID;
    *out=last_pipeline_;return STRATUM_OK;
}
StratumResult Device::info(StratumGpuInfo* out) {
    if(!out || out->size!=sizeof(*out)) return STRATUM_INVALID;
    *out=info_;
    return STRATUM_OK;
}
StratumResult Device::stats(StratumRenderStats* out) {
    if(!out || out->size!=sizeof(*out)) return STRATUM_INVALID;
    check("Read Renderer diagnostics");
    *out=stats_;
    out->buffers=vertices_.count()+indices_.count();out->meshes=meshes_.count();
    out->textures=textures_.count();out->programs=programs_.count()+3+(grid_.id!=0)+(shadow_program_.id!=0)+(sky_program_.id!=0);
    out->targets=targets_.count();out->queries=static_cast<uint32_t>(timing_.size());
    auto tally=[&](const auto& resource){out->storage_bytes+=resource.bytes;};
    vertices_.each(tally);indices_.each(tally);textures_.each(tally);
    targets_.each([&](const Target& t){out->storage_bytes+=uint64_t{t.width}*t.height*(16+12*t.msaa.samples);});
    out->storage_bytes+=uint64_t{shadow_size_}*shadow_size_*4*cascade_count_;
    out->debug_high=high_.load();out->debug_medium=medium_.load(); out->debug_medium_performance=medium_performance_.load();
    return STRATUM_OK;
}
StratumResult Device::gpu_time(StratumGpuTime* out) {
    if(!out) return STRATUM_INVALID;
    if(active_) return STRATUM_WRONG_STATE;
    for(auto& slot:timing_) if(slot.pending){
        GLint available{};
        gl_.GetQueryObjectiv(slot.query.id,GL_QUERY_RESULT_AVAILABLE,&available);
        if(!available) continue;
        GLuint64 elapsed{};
        gl_.GetQueryObjectui64v(slot.query.id,GL_QUERY_RESULT,&elapsed);
        *out={slot.tag,elapsed};
        slot.pending=false;
        return STRATUM_OK;
    }
    return STRATUM_NOT_FOUND;
}
}

namespace stratum::render {
using namespace stratum::math;
StratumResult Device::lighting_configure(const StratumEditorLightingOptions* opt){
    if(active_)return STRATUM_WRONG_STATE;
    if(!opt||opt->size!=sizeof(*opt)||opt->enabled>1||opt->sky>1||
       (opt->shadow_size!=0&&opt->shadow_size!=1024&&opt->shadow_size!=2048))return STRATUM_INVALID;
    lighting_=*opt;return STRATUM_OK;
}
StratumResult Device::lighting_info(StratumEditorLightingInfo* out){
    if(!out||out->size!=sizeof(*out))return STRATUM_INVALID;
    *out=lighting_info_;return STRATUM_OK;
}
StratumResult Device::lighting_prepare(const StratumRenderFrame* frame,const float* focus,uint32_t ortho,
                                       const StratumDraw* draws,uint32_t count){
    if(active_)return STRATUM_WRONG_STATE;
    auto masked=std::exchange(masked_casters_,{});
    finish_query();prepared_=false;lighting_info_={sizeof(lighting_info_),0,0,0,0};
    if(!frame||frame->size!=sizeof(*frame)||!focus||ortho>1||count>100000||(count&&!draws)||
       !finite(frame->view_projection)||!finite(frame->eye)||!finite(frame->light)||!finite(std::span(focus,3)))return STRATUM_INVALID;
    const auto sun=TryNormalize(Vec3{frame->light[0],frame->light[1],frame->light[2]});
    if(!sun)return STRATUM_INVALID;
    if(!lighting_.enabled||!lighting_.shadow_size){for(auto& f:shadow_frames_)f.reset();for(auto& t:shadow_depths_)t.reset();shadow_size_=cascade_count_=0;}
    if(!lighting_.enabled){prepared_=true;prepared_tag_=frame->tag;return STRATUM_OK;}
    if(lighting_.sky&&!ortho&&!sky_program_.id){
        auto candidate=link("present.vert","sky.frag");
        sky_vp_=gl_.GetUniformLocation(candidate.id,"uVP");sky_light_=gl_.GetUniformLocation(candidate.id,"uLight");
        if(sky_vp_<0||sky_light_<0)return STRATUM_FAILED;
        sky_program_=std::move(candidate);
    }
    if(lighting_.sky&&!ortho){Mat4 inv{};if(!TryInverse(matrix(frame->view_projection),inv))return STRATUM_INVALID;
        std::copy_n(inv.data(),16,sky_inverse_vp_.begin());}
    lighting_info_={sizeof(lighting_info_),1,0,lighting_.sky&&!ortho?1u:0u,0};
    if(lighting_.shadow_size){
        const uint32_t size=lighting_.shadow_size;
        if(size>info_.max_texture)return STRATUM_INVALID;
        // Validate the entire caster list before binding or changing GPU state.
        for(uint32_t i=0;i<count;++i){const auto& d=draws[i];if(d.size!=sizeof(d)||!meshes_.get(d.mesh)||!IsAffine(matrix(d.model)))return STRATUM_INVALID;}
        if(!shadow_program_.id){
            auto candidate=link("shadow.vert","shadow.frag");
            shadow_vp_=gl_.GetUniformLocation(candidate.id,"uVP");shadow_model_=gl_.GetUniformLocation(candidate.id,"uModel");
            if(shadow_vp_<0||shadow_model_<0)return STRATUM_FAILED;
            shadow_program_=std::move(candidate);
        }
        const uint32_t cascades=ortho?1u:3u;
        // Fit actual camera frustum slices. Orthographic has constant projected scale,
        // so one fitted map is enough. Perspective uses three overlapped slices.
        const Vec3 eye{frame->eye[0],frame->eye[1],frame->eye[2]},look{focus[0],focus[1],focus[2]};
        const auto forward=TryNormalize(look-eye);if(!forward)return STRATUM_INVALID;
        Mat4 inv{};if(!TryInverse(matrix(frame->view_projection),inv))return STRATUM_INVALID;
        std::array<Vec3,4> nearCorners{},farCorners{};
        for(int i=0;i<4;++i){const float x=(i&1)?1.f:-1.f,y=(i&2)?1.f:-1.f;
            const auto a=inv*Vec4{x,y,-1,1},b=inv*Vec4{x,y,1,1};
            if(std::abs(a.w)<1e-9f||std::abs(b.w)<1e-9f)return STRATUM_INVALID;
            nearCorners[i]={a.x/a.w,a.y/a.w,a.z/a.w};farCorners[i]={b.x/b.w,b.y/b.w,b.z/b.w};}
        const float nearDepth=Dot(nearCorners[0]-eye,*forward),farDepth=Dot(farCorners[0]-eye,*forward);
        if(!IsFinite(nearDepth)||!IsFinite(farDepth)||farDepth<=nearDepth)return STRATUM_INVALID;
        const Vec3 hint=std::abs(sun->z)>.98f?Vec3{0,1,0}:Vec3{0,0,1};
        const auto right=TryNormalize(Cross(-*sun,hint));if(!right)return STRATUM_INVALID;
        const Vec3 up=Cross(*right,-*sun);
        constexpr std::array<float,4> split{0.f,.12f,.36f,1.f};
        for(uint32_t c=0;c<cascades;++c){
            const float start=ortho?0.f:split[c],end=ortho?1.f:split[c+1];
            const float overlap=c?(.12f*(split[c]-split[c-1])):0.f;
            std::array<Vec3,8> corners{};Vec3 center{};
            for(int i=0;i<4;++i){const auto delta=farCorners[i]-nearCorners[i];
                corners[i]=nearCorners[i]+delta*(start-overlap);corners[i+4]=nearCorners[i]+delta*end;
                center=center+corners[i]+corners[i+4];}
            center=center*.125f;float half=0;
            for(const auto& corner:corners){const auto offset=corner-center;
                half=std::max(half,ortho?std::max(std::abs(Dot(offset,*right)),std::abs(Dot(offset,up))):std::sqrt(Dot(offset,offset)));}
            half=std::ceil(std::max(half,50.f)*1.03f/25.f)*25.f;
            const float texel=2*half/static_cast<float>(size);
            center=center+*right*(std::round(Dot(center,*right)/texel)*texel-Dot(center,*right));
            center=center+up*(std::round(Dot(center,up)/texel)*texel-Dot(center,up));
            float zHalf=0;for(const auto& corner:corners)zHalf=std::max(zHalf,std::abs(Dot(corner-center,*sun)));
            // Include upstream off-screen casters up to 45m beyond the receivers.
            const float lightDistance=zHalf+4500.f,depthSpan=2*zHalf+9000.f;
            const auto view=TryLookAtRH(center+*sun*lightDistance,center,up);
            const auto proj=TryOrthographicRH_NO(-half,half,-half,half,1.f,depthSpan);
            if(!view||!proj)return STRATUM_INVALID;
            const auto vp=*proj**view;std::copy_n(vp.data(),16,light_vps_.begin()+c*16);
            cascade_params_[c*4]=nearDepth+(farDepth-nearDepth)*end;
            cascade_params_[c*4+1]=nearDepth+(farDepth-nearDepth)*(end-.12f*(end-start));
            cascade_params_[c*4+2]=texel;cascade_params_[c*4+3]=depthSpan-1.f;
        }
        shadow_forward_={forward->x,forward->y,forward->z};
        if(shadow_size_!=size||cascade_count_!=cascades){
            std::array<Name,3> textures{},frames{};
            for(uint32_t c=0;c<cascades;++c){
                auto& tex=textures[c];auto& fbo=frames[c];tex=Name(gl_,GL_TEXTURE);fbo=Name(gl_,GL_FRAMEBUFFER);
                gl_.CreateTextures(GL_TEXTURE_2D,1,&tex.id);gl_.CreateFramebuffers(1,&fbo.id);
                if(!tex.id||!fbo.id)return STRATUM_FAILED;
                gl_.TextureStorage2D(tex.id,1,GL_DEPTH_COMPONENT24,size,size);
                gl_.TextureParameteri(tex.id,GL_TEXTURE_MIN_FILTER,GL_NEAREST);gl_.TextureParameteri(tex.id,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                gl_.TextureParameteri(tex.id,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);gl_.TextureParameteri(tex.id,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                gl_.NamedFramebufferTexture(fbo.id,GL_DEPTH_ATTACHMENT,tex.id,0);
                gl_.NamedFramebufferDrawBuffer(fbo.id,GL_NONE);gl_.NamedFramebufferReadBuffer(fbo.id,GL_NONE);
                if(gl_.CheckNamedFramebufferStatus(fbo.id,GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE||!check("Shadow allocation"))return STRATUM_FAILED;
            }
            shadow_frames_=std::move(frames);shadow_depths_=std::move(textures);shadow_size_=size;cascade_count_=cascades;
        }
        // One elapsed-time query covers all shadow passes plus scene, resolve and present draw.
        // It deliberately excludes SwapBuffers, native HUD and CPU-only setup before this point.
        start_query(frame->tag);
        for(uint32_t c=0;c<cascades;++c){
            reset_state();gl_.BindFramebuffer(GL_FRAMEBUFFER,shadow_frames_[c].id);gl_.Viewport(0,0,size,size);
            gl_.Disable(GL_STENCIL_TEST);gl_.Enable(GL_DEPTH_TEST);gl_.DepthFunc(GL_LESS);gl_.DepthMask(GL_TRUE);
            gl_.Disable(GL_CULL_FACE);gl_.ColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
            constexpr GLfloat one=1;gl_.ClearBufferfv(GL_DEPTH,0,&one);
            gl_.UseProgram(shadow_program_.id);gl_.ProgramUniformMatrix4fv(shadow_program_.id,shadow_vp_,1,GL_FALSE,light_vps_.data()+c*16);
            for(uint32_t i=0;i<count;++i){const auto& d=draws[i];const auto* mesh=meshes_.get(d.mesh);
                if(d.mode!=STRATUM_LIT||mesh->primitive!=GL_TRIANGLES)continue;
                gl_.ProgramUniformMatrix4fv(shadow_program_.id,shadow_model_,1,GL_FALSE,d.model);gl_.BindVertexArray(mesh->vao.id);
                if(mesh->indices)gl_.DrawElements(GL_TRIANGLES,mesh->count,GL_UNSIGNED_INT,nullptr);
                else gl_.DrawArrays(GL_TRIANGLES,0,mesh->count);
                ++lighting_info_.shadow_draws;
            }
            auto maskView=*frame;
            std::copy_n(light_vps_.data()+c*16,16,maskView.view_projection);
            for(const auto& packet:masked){
                const auto result=mx_submit(packet,maskView,true);
                if(result!=STRATUM_OK){reset_state();finish_query();return result;}
                ++lighting_info_.shadow_draws;
            }
        }
        reset_state();if(!check("Editor shadow passes")){finish_query();return STRATUM_FAILED;}
        lighting_info_.shadow_size=size;
    }
    prepared_=true;prepared_tag_=frame->tag;return STRATUM_OK;
}
}
