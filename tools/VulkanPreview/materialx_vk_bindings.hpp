#pragma once
// Upstream shader reflection via the Vulkan SDK's Apache-2.0 SPIRV-Reflect.
// No GLSL rewriting or independently implemented material expressions.
#include "provider.hpp"
#include <stratum/materialx_environment.hpp>
#include <shaderc/shaderc.hpp>
#include <spirv_reflect.h>
#include <sstream>
#include <locale>
#include <stdexcept>
#include <cstring>
#include <cmath>
#include <memory>

namespace stratum::vkpreview::mxvk {
using Json=nlohmann::json;
inline void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline std::vector<uint32_t> compile(const std::string& source,shaderc_shader_kind kind){
    check(!source.empty()&&source.size()<=400000,"MaterialX Vulkan source size");
    shaderc::Compiler compiler;check(compiler.IsValid(),"Shaderc unavailable");shaderc::CompileOptions options;
    options.SetTargetEnvironment(shaderc_target_env_vulkan,shaderc_env_version_vulkan_1_1);
    // Keep names and uniform block members for reflection; do not infer offsets from GLSL.
    options.SetOptimizationLevel(shaderc_optimization_level_zero);options.SetGenerateDebugInfo();
    auto result=compiler.CompileGlslToSpv(source,kind,"MaterialX",options);
    if(result.GetCompilationStatus()!=shaderc_compilation_status_success)throw std::runtime_error("MaterialX Shaderc: "+result.GetErrorMessage().substr(0,1800));
    std::vector<uint32_t> words(result.cbegin(),result.cend());check(!words.empty()&&words.size()<=1024*1024,"MaterialX SPIR-V size");return words;
}
struct Reflection {
    SpvReflectShaderModule module{};
    explicit Reflection(const std::vector<uint32_t>& words){check(spvReflectCreateShaderModule(words.size()*4,words.data(),&module)==SPV_REFLECT_RESULT_SUCCESS,"MaterialX SPIR-V reflection failed");}
    ~Reflection(){spvReflectDestroyShaderModule(&module);}
    Reflection(const Reflection&)=delete;Reflection& operator=(const Reflection&)=delete;
    std::vector<SpvReflectDescriptorBinding*> bindings(){uint32_t count{};check(spvReflectEnumerateDescriptorBindings(&module,&count,nullptr)==SPV_REFLECT_RESULT_SUCCESS&&count<=32,"MaterialX descriptor count");std::vector<SpvReflectDescriptorBinding*> out(count);check(spvReflectEnumerateDescriptorBindings(&module,&count,out.data())==SPV_REFLECT_RESULT_SUCCESS,"MaterialX descriptor reflection");return out;}
    std::vector<SpvReflectInterfaceVariable*> inputs(){uint32_t count{};check(spvReflectEnumerateInputVariables(&module,&count,nullptr)==SPV_REFLECT_RESULT_SUCCESS&&count<=32,"MaterialX input count");std::vector<SpvReflectInterfaceVariable*> out(count);check(spvReflectEnumerateInputVariables(&module,&count,out.data())==SPV_REFLECT_RESULT_SUCCESS,"MaterialX input reflection");return out;}
};
inline std::string_view name(const char* p){return p?std::string_view(p):std::string_view{};}
inline const Json* port(const Json& stage,std::string_view variable,std::string_view blockKey={}){
    for(const auto& block:stage.at("uniforms")){
        if(!blockKey.empty()&&block.at("key").get<std::string>()!=blockKey)continue;
        for(const auto& p:block.at("ports"))if(p.at("variable").get<std::string>()==variable)return &p;
    }return nullptr;
}
inline void put(std::vector<uint8_t>& bytes,size_t at,const void* data,size_t size){check(at<=bytes.size()&&size<=bytes.size()-at,"MaterialX reflected uniform write out of range");std::memcpy(bytes.data()+at,data,size);}
template<class T> inline void putValue(std::vector<uint8_t>& bytes,size_t at,const T& v){put(bytes,at,&v,sizeof(v));}
// Locale-independent upstream value strings (comma-separated MaterialX values).
inline std::vector<float> floats(std::string text,size_t count){
    std::replace(text.begin(),text.end(),',',' ');std::istringstream stream(text);stream.imbue(std::locale::classic());std::vector<float> result(count);
    for(auto& f:result)check(bool(stream>>f)&&std::isfinite(f),"Invalid MaterialX numeric uniform");stream>>std::ws;check(stream.eof(),"Unexpected MaterialX numeric uniform data");return result;
}
inline int32_t integer(const std::string& text){std::istringstream stream(text);stream.imbue(std::locale::classic());int32_t n{};check(bool(stream>>n),"Invalid MaterialX integer uniform");stream>>std::ws;check(stream.eof(),"Unexpected MaterialX integer uniform data");return n;}
inline void packPublic(std::vector<uint8_t>& bytes,const SpvReflectBlockVariable& member,const Json& p){
    const auto type=p.at("type").get<std::string>(),value=p.at("value").get<std::string>();const size_t at=member.offset;
    if(type=="surfaceshader"||type=="displacementshader"){
        // The default, disconnected back surface/displacement placeholders are not used by the opaque preview.
        check(value.empty()&&member.member_count>0,"Unsupported MaterialX surface/displacement uniform");return;
    }
    check(member.member_count==0&&member.array.dims_count==0,"Unsupported MaterialX public uniform aggregate");
    if(type=="integer"||type=="boolean"||type=="string"){
        check(member.size>=4,"Invalid reflected scalar size");int32_t v{};
        if(type=="integer")v=integer(value);
        else if(type=="boolean"){check(value=="true"||value=="false"||value=="1"||value=="0","Invalid MaterialX boolean");v=value=="true"||value=="1";}
        else check(value.empty(),"Non-empty MaterialX string uniforms are not supported by this preview");
        putValue(bytes,at,v);return;
    }
    size_t n=type=="float"?1:type=="vector2"?2:(type=="vector3"||type=="color3")?3:(type=="vector4"||type=="color4")?4:0;
    if(n){check(member.size>=4*n,"Invalid reflected vector size");auto data=floats(value,n);put(bytes,at,data.data(),n*4);return;}
    // MaterialX matrix values are written row-major; SPIR-V records the actual column stride.
    n=type=="matrix33"?3:type=="matrix44"?4:0;
    check(n&&member.numeric.matrix.stride>=4*n&&member.numeric.matrix.column_count==n&&member.numeric.matrix.row_count==n&&!(member.decoration_flags&SPV_REFLECT_DECORATION_ROW_MAJOR),"Unsupported MaterialX matrix uniform");
    auto data=floats(value,n*n);for(size_t col=0;col<n;++col)for(size_t row=0;row<n;++row)putValue(bytes,at+col*member.numeric.matrix.stride+row*4,data[row*n+col]);
}
inline void packMatrix(std::vector<uint8_t>& bytes,const SpvReflectBlockVariable& member,const Mat4& matrix){
    check(member.numeric.matrix.stride==16&&member.numeric.matrix.column_count==4&&member.numeric.matrix.row_count==4&&!(member.decoration_flags&SPV_REFLECT_DECORATION_ROW_MAJOR)&&member.size>=64,"Unsupported MaterialX runtime matrix layout");put(bytes,member.offset,matrix.data(),64);
}
inline std::vector<uint8_t> uniformBytes(const SpvReflectBlockVariable& block,const Json& stage,const MxCapture& draw){
    const auto size=std::max(block.size,block.padded_size);check(size>0&&size<=65536,"MaterialX uniform block size");std::vector<uint8_t> bytes(size);
    for(uint32_t i=0;i<block.member_count;++i){const auto& m=block.members[i];const auto key=name(m.name);
        if(key=="u_worldMatrix")packMatrix(bytes,m,draw.model);
        else if(key=="u_viewProjectionMatrix")packMatrix(bytes,m,clipCorrection()*draw.vp);
        else if(key=="u_worldInverseTransposeMatrix"){const auto normal=TryNormalMatrix(draw.model);check(bool(normal),"MaterialX singular model");packMatrix(bytes,m,FromLinear(*normal));}
        else if(key=="u_viewPosition"){const float v[]{draw.eye.x,draw.eye.y,draw.eye.z};check(m.size>=12,"MaterialX view position layout");put(bytes,m.offset,v,sizeof(v));}
        else if(key=="u_envMatrix")packMatrix(bytes,m,stratum::mxenv::matrix(draw.environment));
        else if(key=="u_envRadianceMips")putValue(bytes,m.offset,static_cast<int32_t>(draw.environment.radiance_mips));
        else if(key=="u_envRadianceSamples")putValue(bytes,m.offset,static_cast<int32_t>(draw.environment.samples));
        else if(key=="u_envLightIntensity")putValue(bytes,m.offset,draw.environment.intensity);
        else if(key=="u_alphaThreshold")putValue(bytes,m.offset,draw.render.blend==STRATUM_MX_MASKED?draw.render.cutoff:0.f);
        else if(key=="u_refractionTwoSided")putValue(bytes,m.offset,int32_t{0});
        else if(key=="u_numActiveLightSources"){check(m.size>=4,"MaterialX active light layout");putValue(bytes,m.offset,int32_t{1});}
        else if(key=="u_lightData"){
            check(m.member_count>0&&m.array.dims_count==1&&m.array.dims[0]==1,"MaterialX light array layout");bool direction=false,color=false,type=false,intensity=false;
            for(uint32_t j=0;j<m.member_count;++j){const auto& f=m.members[j];const auto k=name(f.name);const size_t at=size_t(m.offset)+f.offset;
                if(k=="direction"){const float v[]{-draw.light.x,-draw.light.y,-draw.light.z};check(f.size>=12,"MaterialX light direction layout");put(bytes,at,v,sizeof(v));direction=true;}
                else if(k=="color"){const float v[]{1,1,1};check(f.size>=12,"MaterialX light color layout");put(bytes,at,v,sizeof(v));color=true;}
                else if(k=="type"){putValue(bytes,at,int32_t{1});type=true;}
                else if(k=="intensity"){putValue(bytes,at,2.f);intensity=true;}
                else check(k.starts_with("pad"),"Unknown MaterialX light field");
            }check(direction&&color&&type&&intensity,"Incomplete MaterialX directional light");
        }else{
            const auto* p=port(stage,key,"PublicUniforms");check(p!=nullptr&&!key.starts_with("u_"),"Unsupported MaterialX runtime uniform");packPublic(bytes,m,*p);
        }
    }return bytes;
}
inline std::shared_ptr<const TextureImage> imageFor(const Json& report,const Json& stage,std::string_view sampler,const MxCapture& draw){
    if(!stratum::mxenv::resource(sampler).empty()){
        const auto* env=port(stage,sampler,"PrivateUniforms");check(env&&env->at("type")=="filename","Missing MaterialX environment interface");
        auto at=draw.samplers.find(std::string(sampler));check(at!=draw.samplers.end(),"Missing MaterialX environment image");return at->second;
    }
    const auto* p=port(stage,sampler);check(p&&p->at("type")=="filename","Unbound MaterialX Vulkan sampler");const auto id=p->at("value").get<std::string>();
    check(std::find(report.at("textures").begin(),report.at("textures").end(),id)!=report.at("textures").end(),"MaterialX texture not in asset manifest");
    // The CPU capture uses the existing OpenGL submission contract to resolve
    // textures. One asset may have distinct color and data views in the same material.
    const bool linearData=p->value("linearData",false);
    for(const auto* s:{"vertexInterface","fragmentInterface"})for(const auto& b:report.at("openGL").at(s).at("uniforms"))for(const auto& q:b.at("ports"))if(q.at("type")=="filename"&&q.at("value")==id&&q.value("linearData",false)==linearData){
        auto at=draw.samplers.find(q.at("variable").get<std::string>());if(at!=draw.samplers.end())return at->second;
    }throw std::runtime_error("MaterialX captured image missing");
}
}
