#include "device.hpp"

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
    gl_.BindVertexArray(0);gl_.BindTextureUnit(0,0);gl_.UseProgram(0);
    gl_.PolygonMode(GL_FRONT_AND_BACK,GL_FILL);gl_.FrontFace(GL_CCW);
    gl_.Disable(GL_DEPTH_TEST);gl_.Disable(GL_CULL_FACE);gl_.Disable(GL_BLEND);
    gl_.Disable(GL_SCISSOR_TEST);gl_.Disable(GL_FRAMEBUFFER_SRGB);
    gl_.DepthMask(GL_TRUE);gl_.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
}
void Device::finish_query() noexcept {
    if(!active_query_) return;
    gl_.EndQuery(GL_TIME_ELAPSED);
    active_query_->pending=true;
    active_query_=nullptr;
}
StratumResult Device::begin(const StratumRenderFrame* in) {
    if(active_) return STRATUM_WRONG_STATE;
    if(!in || in->size!=sizeof(*in) || !finite(in->view_projection) || !finite(in->eye) ||
       !finite(in->clear) || !finite(in->light)) return STRATUM_INVALID;
    const auto light=TryNormalize(Vec3{in->light[0],in->light[1],in->light[2]});
    if(!light) return STRATUM_INVALID;
    active_=targets_.get(in->target);
    if(!active_) return STRATUM_NOT_FOUND;
    frame_=*in;
    frame_.light[0]=light->x;frame_.light[1]=light->y;frame_.light[2]=light->z;
    stats_.draws=stats_.triangles=stats_.lines=0;
    for(auto& q:timing_) if(!q.pending){
        q.tag=in->tag;
        active_query_=&q;
        gl_.BeginQuery(GL_TIME_ELAPSED,q.query.id);
        break;
    }
    if(!active_query_) ++stats_.gpu_dropped;

    gl_.BindFramebuffer(GL_FRAMEBUFFER,active_->frame.id);
    gl_.Viewport(0,0,static_cast<GLsizei>(active_->width),static_cast<GLsizei>(active_->height));
    gl_.Disable(GL_SCISSOR_TEST);gl_.Disable(GL_BLEND);gl_.Disable(GL_DITHER);gl_.Disable(GL_STENCIL_TEST);
    gl_.Enable(GL_FRAMEBUFFER_SRGB);gl_.Enable(GL_DEPTH_TEST);gl_.Enable(GL_CULL_FACE);
    gl_.DepthFunc(GL_LESS);gl_.DepthMask(GL_TRUE);gl_.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    gl_.CullFace(GL_BACK);gl_.FrontFace(GL_CCW);gl_.PolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    constexpr GLfloat depth=1;
    gl_.ClearBufferfv(GL_COLOR,0,frame_.clear);
    gl_.ClearBufferfv(GL_DEPTH,0,&depth);
    return STRATUM_OK;
}
StratumResult Device::draw(const StratumDraw* d) {
    if(!active_) return STRATUM_WRONG_STATE;
    if(!d || d->size!=sizeof(*d) || d->mode<STRATUM_LIT || d->mode>STRATUM_WIREFRAME ||
       !finite(d->tint) || !IsFinite(d->specular) || d->specular<0 || d->specular>1 ||
       !IsFinite(d->shininess) || d->shininess<1 || d->shininess>256) return STRATUM_INVALID;
    const auto* mesh=meshes_.get(d->mesh);
    const auto* tex=d->texture?textures_.get(d->texture):nullptr;
    const auto* program=d->program?programs_.get(d->program):&material_;
    if(!mesh || (d->texture&&!tex) || !program) return STRATUM_NOT_FOUND;
    const auto model=matrix(d->model);
    if(!IsAffine(model)) return STRATUM_INVALID;
    auto normal=Mat3::Identity();
    const bool lines=mesh->primitive==GL_LINES,lit=!lines&&d->mode==STRATUM_LIT;
    if(lit){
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
    gl_.ProgramUniform1i(p,program->colored,mesh->color?1:0);gl_.ProgramUniform1i(p,program->lit,lit?1:0);
    gl_.ProgramUniform1i(p,program->textured,tex?1:0);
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
StratumResult Device::end(uint32_t w,uint32_t h) {
    if(!active_) return STRATUM_WRONG_STATE;
    if((w||h) && !ValidExtent(w,h,info_.max_texture,4)) return STRATUM_INVALID;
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
    active_=nullptr;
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
    out->textures=textures_.count();out->programs=programs_.count()+2;
    out->targets=targets_.count();out->queries=static_cast<uint32_t>(timing_.size());
    auto tally=[&](const auto& resource){out->storage_bytes+=resource.bytes;};
    vertices_.each(tally);indices_.each(tally);textures_.each(tally);
    targets_.each([&](const Target& t){out->storage_bytes+=uint64_t{t.width}*t.height*8;});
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
