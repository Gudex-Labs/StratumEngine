#pragma once

#include <GL/glcorearb.h>
#include <stratum/gl_window.h>
#include "overlay_batch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace stratum::editor {
class EditorOverlayPass : public OverlayBatch {
    GLuint program_{},vao_{},buffer_{};

#define OVERLAY_GL(X) \
 X(PFNGLCREATESHADERPROC,CreateShader) X(PFNGLSHADERSOURCEPROC,ShaderSource) \
 X(PFNGLCOMPILESHADERPROC,CompileShader) X(PFNGLGETSHADERIVPROC,GetShaderiv) X(PFNGLDELETESHADERPROC,DeleteShader) \
 X(PFNGLCREATEPROGRAMPROC,CreateProgram) X(PFNGLATTACHSHADERPROC,AttachShader) X(PFNGLLINKPROGRAMPROC,LinkProgram) \
 X(PFNGLGETPROGRAMIVPROC,GetProgramiv) X(PFNGLDELETEPROGRAMPROC,DeleteProgram) X(PFNGLUSEPROGRAMPROC,UseProgram) \
 X(PFNGLCREATEBUFFERSPROC,CreateBuffers) X(PFNGLDELETEBUFFERSPROC,DeleteBuffers) \
 X(PFNGLNAMEDBUFFERDATAPROC,NamedBufferData) X(PFNGLNAMEDBUFFERSUBDATAPROC,NamedBufferSubData) \
 X(PFNGLCREATEVERTEXARRAYSPROC,CreateVertexArrays) X(PFNGLDELETEVERTEXARRAYSPROC,DeleteVertexArrays) \
 X(PFNGLVERTEXARRAYVERTEXBUFFERPROC,VertexArrayVertexBuffer) X(PFNGLENABLEVERTEXARRAYATTRIBPROC,EnableVertexArrayAttrib) \
 X(PFNGLVERTEXARRAYATTRIBFORMATPROC,VertexArrayAttribFormat) X(PFNGLVERTEXARRAYATTRIBBINDINGPROC,VertexArrayAttribBinding) \
 X(PFNGLBINDVERTEXARRAYPROC,BindVertexArray) X(PFNGLBINDFRAMEBUFFERPROC,BindFramebuffer) X(PFNGLDRAWBUFFERPROC,DrawBuffer) \
 X(PFNGLVIEWPORTPROC,Viewport) X(PFNGLENABLEPROC,Enable) X(PFNGLDISABLEPROC,Disable) X(PFNGLDEPTHMASKPROC,DepthMask) \
 X(PFNGLCOLORMASKPROC,ColorMask) X(PFNGLBLENDFUNCSEPARATEPROC,BlendFuncSeparate) X(PFNGLBLENDEQUATIONPROC,BlendEquation) \
 X(PFNGLPOLYGONMODEPROC,PolygonMode) X(PFNGLDRAWARRAYSPROC,DrawArrays) X(PFNGLGETERRORPROC,GetError)
#define MEMBER(type,name) type name{};
    OVERLAY_GL(MEMBER)
#undef MEMBER

    GLuint shader(GLenum type,const char* code) {
        const auto id=CreateShader(type);
        if(!id)throw std::runtime_error("Could not allocate editor overlay shader");
        ShaderSource(id,1,&code,nullptr);
        CompileShader(id);
        GLint ok{};GetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if(!ok){DeleteShader(id);throw std::runtime_error("Editor overlay shader compilation failed");}
        return id;
    }

public:
    EditorOverlayPass()=default;
    EditorOverlayPass(const EditorOverlayPass&)=delete;
    EditorOverlayPass& operator=(const EditorOverlayPass&)=delete;
    ~EditorOverlayPass(){shutdown();}

    void initialize(const StratumGlWindowFunctions& api,void* context) {
#define LOAD(type,name) name=reinterpret_cast<type>(api.proc(context,"gl" #name)); \
        if(!name)throw std::runtime_error("Missing OpenGL entry point for editor overlay: gl" #name);
        OVERLAY_GL(LOAD)
#undef LOAD
        constexpr auto vertex=R"(#version 450 core
layout(location=0) in vec2 position;
layout(location=1) in vec4 color;
out vec4 vertexColor;
void main() { gl_Position=vec4(position,0,1); vertexColor=color; })";
        constexpr auto fragment=R"(#version 450 core
in vec4 vertexColor;
layout(location=0) out vec4 pixel;
void main() { pixel=vertexColor; })";
        const auto vs=shader(GL_VERTEX_SHADER,vertex);
        GLuint fs{};
        try {fs=shader(GL_FRAGMENT_SHADER,fragment);}catch(...){DeleteShader(vs);throw;}
        program_=CreateProgram();
        if(program_){AttachShader(program_,vs);AttachShader(program_,fs);LinkProgram(program_);}
        DeleteShader(vs);DeleteShader(fs);
        GLint linked{};
        if(program_)GetProgramiv(program_,GL_LINK_STATUS,&linked);
        if(!linked)throw std::runtime_error("Editor overlay program link failed");
        CreateVertexArrays(1,&vao_);CreateBuffers(1,&buffer_);
        NamedBufferData(buffer_,capacity_*sizeof(Vertex),nullptr,GL_STREAM_DRAW);
        VertexArrayVertexBuffer(vao_,0,buffer_,0,sizeof(Vertex));
        VertexArrayAttribFormat(vao_,0,2,GL_FLOAT,GL_FALSE,offsetof(Vertex,xy));
        VertexArrayAttribFormat(vao_,1,4,GL_FLOAT,GL_FALSE,offsetof(Vertex,rgba));
        for(GLuint attr=0;attr<2;++attr){EnableVertexArrayAttrib(vao_,attr);VertexArrayAttribBinding(vao_,attr,0);}
        if(!vao_||!buffer_||GetError()!=GL_NO_ERROR)throw std::runtime_error("Editor overlay buffer initialization failed");
        vertices_.reserve(8192);
    }

    void shutdown() noexcept {
        if(buffer_)DeleteBuffers(1,&buffer_);
        if(vao_)DeleteVertexArrays(1,&vao_);
        if(program_)DeleteProgram(program_);
        buffer_=vao_=program_=0;
    }

    size_t submit() {
        if(vertices_.empty())return 0;
        BindFramebuffer(GL_FRAMEBUFFER,0);DrawBuffer(GL_BACK);
        Viewport(0,0,static_cast<GLsizei>(width_),static_cast<GLsizei>(height_));
        Disable(GL_DEPTH_TEST);Disable(GL_CULL_FACE);Disable(GL_SCISSOR_TEST);Disable(GL_STENCIL_TEST);Disable(GL_FRAMEBUFFER_SRGB);
        PolygonMode(GL_FRONT_AND_BACK,GL_FILL);ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        DepthMask(GL_FALSE);Enable(GL_BLEND);BlendEquation(GL_FUNC_ADD);
        BlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        NamedBufferSubData(buffer_,0,static_cast<GLsizeiptr>(vertices_.size()*sizeof(Vertex)),vertices_.data());
        UseProgram(program_);BindVertexArray(vao_);DrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(vertices_.size()));
        BindVertexArray(0);UseProgram(0);Disable(GL_BLEND);DepthMask(GL_TRUE);
        BlendFuncSeparate(GL_ONE,GL_ZERO,GL_ONE,GL_ZERO);
        if(GetError()!=GL_NO_ERROR)throw std::runtime_error("Editor overlay OpenGL submission failed");
        return vertices_.size()/3;
    }
};
#undef OVERLAY_GL
}
