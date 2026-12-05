#pragma once
#include <stratum/material_graph.hpp>
#include <vector>

namespace stratum::materials::shader {
// Typed, deterministic surface IR; base-color descriptor is retained for legacy consumers.
enum class Type { scalar, rgb };
enum class Op { literal, sample, multiply, add, oneMinus };
struct Instruction {
    Type type=Type::rgb;
    Op op=Op::literal;
    std::string node;
    std::array<double,3> value{};
    size_t a=0,b=0,binding=0;
    int channel=-1;
};
struct Binding { std::string kind,id; };
struct Program {
    Json material;
    std::vector<Instruction> code;
    std::vector<Binding> bindings;
    size_t output=0;
    std::map<std::string,size_t> surfaceOutputs;
    bool extendedBindings=false;
};
enum class ShaderTarget { openGL, vulkan };
enum class SampleSource { uniform, sceneOpenGL, sceneVulkan };
std::string materialx_surface_source(const Program&,ShaderTarget,SampleSource);
inline const char* type_name(Type t){return t==Type::scalar?"float":"vec3";}
inline const char* op_name(Op op){
    switch(op){case Op::literal:return "literal";case Op::sample:return "sample";case Op::multiply:return "multiply";case Op::add:return "add";case Op::oneMinus:return "oneMinus";}
    throw std::logic_error("Unknown shader operation");
}
inline Program lower(const Json& graph){
    Program p;
    // Strict validation, cycle checking, limits and legacy-compatibility gate
    // are shared with asset save/load. Never accept a graph that can't render.
    p.material=compile_graph(graph);
    p.extendedBindings=graph.at("version")==2;
    std::map<std::string,const Json*> nodes;
    std::map<std::pair<std::string,std::string>,std::string> inputs;
    std::string output;
    for(const auto& n:graph.at("nodes")){
        const auto id=n.at("id").get<std::string>();nodes.emplace(id,&n);
        if(n.at("type")=="Output")output=id;
    }
    for(const auto& l:graph.at("links"))inputs.emplace(std::pair{l.at("to").get<std::string>(),l.at("pin").get<std::string>()},l.at("from").get<std::string>());
    std::map<std::string,size_t> cache;
    std::function<size_t(const std::string&)> emit=[&](const std::string& id)->size_t{
        if(const auto it=cache.find(id);it!=cache.end())return it->second;
        const auto& n=*nodes.at(id);const auto& t=n.at("type");const auto& v=n.at("value");
        const auto input=[&](const char* pin){return emit(inputs.at({id,pin}));};
        Instruction ins;ins.node=id;
        if(t=="Output"&&inputs.contains({id,"Base Color"}))return cache.emplace(id,input("Base Color")).first->second;
        if(t=="Reroute")return cache.emplace(id,input("Input")).first->second;
        if(t=="Output")ins.value={.75,.78,.82};
        else if(t=="Constant"||t=="ScalarParameter"){ins.type=Type::scalar;ins.value.fill(v.get<double>());}
        else if(t=="VectorParameter")ins.value=v.get<std::array<double,3>>();
        else if(t=="SurfacePreset"&&v=="none")ins.value={1,1,1};
        else if(t=="TextureSample"||t=="SurfacePreset"||t=="TextureChannel"){
            ins.op=Op::sample;
            if(t=="TextureChannel"){
                ins.type=Type::scalar;ins.channel=static_cast<int>(texture_channels.find(v.at("channel").get_ref<const std::string&>().front()));
            }
            const Binding binding{t=="SurfacePreset"?"preset":"texture",t=="TextureChannel"?v.at("texture").get<std::string>():v.get<std::string>()};
            const auto found=std::find_if(p.bindings.begin(),p.bindings.end(),[&](const auto& b){return b.kind==binding.kind&&b.id==binding.id;});
            ins.binding=static_cast<size_t>(found-p.bindings.begin());if(found==p.bindings.end())p.bindings.push_back(binding);
        }else if(t=="OneMinus"){
            ins.op=Op::oneMinus;ins.a=input("Input");ins.type=p.code.at(ins.a).type;
        }else if(t=="Multiply"||t=="Add"){
            ins.op=t=="Multiply"?Op::multiply:Op::add;ins.a=input("A");ins.b=input("B");
            ins.type=(p.code.at(ins.a).type==Type::rgb||p.code.at(ins.b).type==Type::rgb)?Type::rgb:Type::scalar;
        }else throw std::logic_error("Unsupported reachable shader expression");
        const auto index=p.code.size();p.code.push_back(std::move(ins));cache.emplace(id,index);return index;
    };
    p.output=emit(output);
    for(const auto pin:pbr_pins){auto it=inputs.find({output,std::string(pin)});if(it!=inputs.end())p.surfaceOutputs.emplace(pin,emit(it->second));}
    return p;
}
inline std::string function_source(const Program& p,ShaderTarget target=ShaderTarget::openGL,
                                   SampleSource samples=SampleSource::uniform){
    auto out=materialx_surface_source(p,target,samples);
    if(p.surfaceOutputs.empty())return out;
    // Cook-Torrance GGX, height-correlated Smith visibility, Schlick Fresnel.
    // Ambient is an explicitly approximate hemisphere, not environment IBL.
    out+=R"GLSL(vec3 stratumPbrShade(vec3 base, StratumPbr p, vec3 n, vec3 v, vec3 l, vec3 h, vec3 ambient, vec3 daylight, float visibility) {
    const float pi=3.14159265359;
    float m=clamp(p.metallic,0.0,1.0), r=clamp(p.roughness,0.045,1.0);
    float a=r*r, a2=a*a;
    float nl=clamp(dot(n,l),0.0,1.0), nv=clamp(dot(n,v),0.0,1.0), nh=clamp(dot(n,h),0.0,1.0), vh=clamp(dot(v,h),0.0,1.0);
    vec3 f0=mix(vec3(0.08*clamp(p.specular,0.0,1.0)),base,m);
    vec3 F=f0+(vec3(1.0)-f0)*pow(1.0-vh,5.0);
    float d=nh*nh*(a2-1.0)+1.0;
    float D=a2/(pi*max(d*d,1e-12));
    float gv=nl*sqrt(max(nv*nv*(1.0-a2)+a2,0.0));
    float gl=nv*sqrt(max(nl*nl*(1.0-a2)+a2,0.0));
    float V=0.5/max(gv+gl,1e-6);
    vec3 kd=(vec3(1.0)-F)*(1.0-m);
    vec3 direct=nl>0.0 && nv>0.0 ? (kd*base/pi+F*D*V)*daylight*nl*visibility : vec3(0.0);
    vec3 indirect=ambient*((vec3(1.0)-f0)*(1.0-m)*base+0.2*f0)*clamp(p.ao,0.0,1.0);
    return direct+indirect+p.emissive;
}
)GLSL";
    return out;
}
// Standalone fragment harness for SDK validation. The shader returns linear
// albedo, not the existing scene's lighting/shadows/postprocessing. The mesh
// pipeline must provide UVs and bind the indicated sRGB resources in M.3b.
inline std::string fragment(const Program& p,bool vulkan){
    std::string out="#version 450 core\nlayout(location = 0) in vec2 vUv;\nlayout(location = 0) out vec4 outColor;\n";
    for(size_t i=0;i<p.bindings.size();++i){const auto b=std::to_string(i);out+=(vulkan?"layout(set = 0, binding = ":"layout(binding = ")+b+") uniform sampler2D uMaterialTexture"+b+";\n";}
    out+=function_source(p,vulkan?ShaderTarget::vulkan:ShaderTarget::openGL);
    if(!p.surfaceOutputs.empty())return out+R"GLSL(void main() {
    vec3 n=vec3(0,0,1), v=vec3(0,0,1), l=normalize(vec3(.3,.4,1));
    outColor=vec4(stratumPbrShade(materialBaseColor(vUv),materialPbr(vUv),n,v,l,normalize(v+l),vec3(.24),vec3(.82),1.0),1.0);
}
)GLSL";
    return out+"void main() { outColor = vec4(materialBaseColor(vUv), 1.0); }\n";
}
inline Json report(const Json& graph){
    const auto p=lower(graph);Json ir=Json::array(),bindings=Json::array();size_t samples=0;
    for(size_t i=0;i<p.code.size();++i){
        const auto& ins=p.code[i];Json row={{"id",i},{"node",ins.node},{"type",type_name(ins.type)},{"op",op_name(ins.op)}};
        if(ins.op==Op::literal)row["value"]=ins.type==Type::scalar?Json(ins.value[0]):Json(ins.value);
        if(ins.op==Op::sample){row["binding"]=ins.binding;if(ins.channel>=0)row["channel"]=std::string(1,texture_channels[ins.channel]);++samples;}
        if(ins.op==Op::oneMinus||ins.op==Op::multiply||ins.op==Op::add)row["a"]=ins.a;
        if(ins.op==Op::multiply||ins.op==Op::add)row["b"]=ins.b;
        ir.push_back(std::move(row));
    }
    for(size_t i=0;i<p.bindings.size();++i)bindings.push_back({{"binding",i},{"kind",p.bindings[i].kind},{"id",p.bindings[i].id}});
    Json result={{"material",p.material},{"shader",{{"version",1},{"generator","MaterialX"},{"ir",std::move(ir)},{"output",p.output},{"bindings",std::move(bindings)},{"sampleCount",samples},{"instructionCount",p.code.size()},{"openGL",fragment(p,false)},{"vulkan",fragment(p,true)}}}};
    if(!p.surfaceOutputs.empty())result["shader"]["surfaceOutputs"]=p.surfaceOutputs;
    return result;
}
} // namespace stratum::materials::shader
