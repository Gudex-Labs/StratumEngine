#include <stratum/shader_graph.hpp>
#include <stratum/materialx_exchange.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
using namespace stratum::materials;
namespace sg=stratum::materials::shader;
namespace mx=stratum::materials::materialx;
void check(bool condition,const char* why){if(!condition)throw std::runtime_error(why);}
template<class F> void rejects(F fn){bool rejected=false;try{fn();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid graph accepted");}
Json node(const char* id,const char* type,Json v){return {{"id",id},{"type",type},{"x",0},{"y",0},{"value",v}};}
Json edge(const char* from,const char* to,const char* pin){return {{"from",from},{"to",to},{"pin",pin}};}
Json graph(Json nodes,Json links){return {{"version",1},{"nodes",std::move(nodes)},{"links",std::move(links)}};}
// Independent interpreter of typed IR; compare its result to existing albedo
// evaluation at several nontrivial linear RGB texture values.
std::array<double,3> evaluate(const sg::Program& p,std::array<double,3> sample){
    std::vector<std::array<double,3>> values;
    for(const auto& ins:p.code){auto v=ins.value;
        if(ins.op==sg::Op::sample)v=sample;
        else if(ins.op==sg::Op::oneMinus)for(size_t c=0;c<3;++c)v[c]=1-values.at(ins.a)[c];
        else if(ins.op==sg::Op::add||ins.op==sg::Op::multiply)for(size_t c=0;c<3;++c)v[c]=ins.op==sg::Op::add?std::min(1.0,values.at(ins.a)[c]+values.at(ins.b)[c]):values.at(ins.a)[c]*values.at(ins.b)[c];
        values.push_back(v);
    }return values.at(p.output);
}
void equivalent(const Json& g){
    const auto p=sg::lower(g);check(p.material==compile_graph(g),"Descriptor mismatch");
    const auto tint=p.material.at("tint").get<std::array<double,3>>();
    for(const auto sample:{std::array{.1,.7,.3},std::array{1.,0.,.4},std::array{.25,.25,.25}}){
        const auto actual=evaluate(p,sample);
        for(size_t c=0;c<3;++c)check(std::abs(actual[c]-tint[c]*(p.bindings.empty()?1:sample[c]))<1e-10,"Typed IR differs from legacy output");
    }
}
int main(int argc,char** argv){try{
    const std::string id="1ee5caf0-35c0-4484-8133-ba4329b532c4:42";
    const auto empty=graph(Json::array({node("out","Output",nullptr)}),Json::array());
    const auto scalar=graph(Json::array({node("out","Output",nullptr),node("c","Constant",.25),node("s","ScalarParameter",.6),node("mul","Multiply",nullptr),node("add","Add",nullptr),node("inv","OneMinus",nullptr)}),Json::array({edge("c","mul","A"),edge("s","mul","B"),edge("c","add","A"),edge("mul","add","B"),edge("add","inv","Input"),edge("inv","out","Base Color")}));
    auto mixed=graph(Json::array({node("tex","TextureSample",id),node("c","Constant",.5),node("tint","VectorParameter",{.5,.25,1.}),node("mul1","Multiply",nullptr),node("mul2","Multiply",nullptr),node("out","Output",nullptr)}),Json::array({edge("tex","mul1","A"),edge("c","mul1","B"),edge("mul1","mul2","A"),edge("tint","mul2","B"),edge("mul2","out","Base Color")}));
    auto preset=mixed;preset["nodes"][0]=node("tex","SurfacePreset","brick");
    auto white=mixed;white["nodes"][0]=node("tex","SurfacePreset","none");
    auto saturate=graph(Json::array({node("v","VectorParameter",{.1,.8,1.}),node("c","Constant",.5),node("add","Add",nullptr),node("inv","OneMinus",nullptr),node("out","Output",nullptr)}),Json::array({edge("v","add","A"),edge("c","add","B"),edge("add","inv","Input"),edge("inv","out","Base Color")}));
    for(const auto& g:{empty,scalar,mixed,preset,white,saturate})equivalent(g);
    auto scalarIR=sg::report(scalar).at("shader");check(scalarIR.at("instructionCount")==5,"Shared constant should appear only once");check(scalarIR.at("ir")[0].at("type")=="float","Scalar type not preserved");check(scalarIR.at("generator")=="MaterialX"&&scalarIR.at("openGL").get<std::string>().find("stratum_splat_4")!=std::string::npos,"MaterialX scalar output promotion missing");
    const auto report=sg::report(mixed);const auto& shader=report.at("shader");const auto gl=shader.at("openGL").get<std::string>(),vk=shader.at("vulkan").get<std::string>();
    check(shader.at("instructionCount")==5&&shader.at("sampleCount")==1,"Incorrect IR stats");
    check(shader.at("bindings")[0].at("id")==id,"Texture binding not preserved");
    check(gl.find("layout(binding = 0)")!=std::string::npos&&vk.find("layout(set = 0, binding = 0)")!=std::string::npos,"API bindings missing");
    check(gl.find("stratum_splat_1")!=std::string::npos&&vk.find("stratum_splat_1")!=std::string::npos,"Explicit scalar broadcast missing");
    check(gl.find(id)==std::string::npos&&vk.find(id)==std::string::npos,"Asset IDs must never enter shader source");
    auto moved=mixed;std::reverse(moved["nodes"].begin(),moved["nodes"].end());std::reverse(moved["links"].begin(),moved["links"].end());moved["nodes"][0]["x"]=500;
    moved["nodes"].push_back(node("note","Comment",{{"text","#include \"not-a-shader.glsl\""},{"width",400},{"height",200}}));
    moved["nodes"].push_back(node("unused","TextureSample",""));
    moved["nodes"].push_back(node("route","Reroute",nullptr));
    // Replace the edge into output (currently first after reversing).
    moved["links"][0]=edge("mul2","route","Input");moved["links"].push_back(edge("route","out","Base Color"));
    check(sg::report(moved)==report,"Layout, comments, reroutes or dead nodes changed semantic shader");
    auto changed=mixed;changed["nodes"][1]["value"]=.7;check(sg::report(changed).at("shader").at("openGL")!=shader.at("openGL"),"Value edit did not change source");
    auto renamed=mixed;renamed["nodes"][0]["id"]="renamed";renamed["links"][0]["from"]="renamed";check(sg::report(renamed).at("shader").at("vulkan")==shader.at("vulkan"),"Node ID should not affect emitted source");
    auto broken=mixed;broken["links"][0]["from"]="mul2";rejects([&]{sg::lower(broken);});
    broken=mixed;broken["links"].erase(broken["links"].begin());rejects([&]{sg::report(broken);});
    broken=mixed;broken["nodes"][1]=node("c","TextureSample",id);rejects([&]{sg::report(broken);});
    broken=mixed;broken["nodes"][1]["value"]=std::numeric_limits<double>::infinity();rejects([&]{sg::report(broken);});
    broken=mixed;broken["nodes"][1]["type"]="CustomGLSL";rejects([&]{sg::report(broken);});
    broken=mixed;broken["links"][4]["pin"]="Metallic";rejects([&]{sg::report(broken);});
    auto pbr=mixed;
    pbr["nodes"].push_back(node("m","Constant",.8));pbr["nodes"].push_back(node("e","VectorParameter",{.3,.1,0.}));pbr["nodes"].push_back(node("r","OneMinus",nullptr));
    pbr["links"].push_back(edge("m","out","Metallic"));pbr["links"].push_back(edge("c","out","Specular"));pbr["links"].push_back(edge("m","r","Input"));pbr["links"].push_back(edge("r","out","Roughness"));pbr["links"].push_back(edge("e","out","Emissive Color"));pbr["links"].push_back(edge("c","out","Ambient Occlusion"));
    const auto p=sg::lower(pbr);check(p.material==sg::lower(mixed).material&&p.surfaceOutputs.size()==5&&p.bindings.size()==1,"PBR compatibility and all outputs");
    check(p.code.at(p.surfaceOutputs.at("Roughness")).type==sg::Type::scalar&&p.code.at(p.surfaceOutputs.at("Emissive Color")).type==sg::Type::rgb,"Surface output types");
    check(parse_graph_document(graph_document(pbr))==p.material,"PBR asset roundtrip");
    check(sg::report(pbr).at("shader").at("surfaceOutputs").size()==5,"PBR report missing pins");
    auto movedPbr=pbr;movedPbr["nodes"][0]["x"]=912;std::reverse(movedPbr["links"].begin(),movedPbr["links"].end());check(sg::report(movedPbr)==sg::report(pbr),"PBR layout changed source");
    auto bad=pbr;bad["links"].back()["from"]="tex";rejects([&]{sg::lower(bad);});
    bad=pbr;bad["links"].back()["from"]="e";rejects([&]{sg::lower(bad);});
    bad=pbr;bad["links"].erase(bad["links"].end()-4);rejects([&]{sg::lower(bad);});
    check(sg::function_source(sg::lower(mixed)).find("StratumPbr")==std::string::npos,"Legacy graph must retain original lighting");
    const auto writeTexture=[&](std::string_view value){check(value==id,"Export lost stable texture ID");return "../Textures/Albedo.stratumtexture";};
    const auto readTexture=[&](std::string_view value){check(value=="../Textures/Albedo.stratumtexture","Wrong relative texture path");return id;};
    for(const auto& original:{scalar,mixed,pbr,saturate}){
        const auto xml=mx::export_graph(original,writeTexture);
        check(xml.find("<standard_surface")!=std::string::npos&&xml.find(id)==std::string::npos,"Expected MaterialX Standard Surface and relative resources");
        const auto imported=mx::import_graph(xml,readTexture);
        const auto a=sg::lower(original),b=sg::lower(imported);
        check(sg::fragment(a,false)==sg::fragment(b,false)&&sg::fragment(a,true)==sg::fragment(b,true),"MaterialX round-trip changed native shader output");
    }
    auto packed=pbr;
    packed["version"]=2;
    const std::string maps="1ee5caf0-35c0-4484-8133-ba4329b532c4:43";
    packed["nodes"].push_back(node("roughnessMap","TextureChannel",{{"texture",maps},{"channel","g"}}));
    packed["nodes"].push_back(node("metallicMap","TextureChannel",{{"texture",maps},{"channel","b"}}));
    for(auto& connection:packed["links"]){
        if(connection.at("pin")=="Roughness")connection["from"]="roughnessMap";
        if(connection.at("pin")=="Metallic")connection["from"]="metallicMap";
    }
    const auto packedProgram=sg::lower(packed);
    check(packedProgram.bindings.size()==2 && packedProgram.bindings.at(1).id==maps,"Expected two texture bindings with deduplicated packed channels");
    check(sg::report(packed).at("shader").at("openGL").get<std::string>().find("texture(uMaterialTexture1, uv)")!=std::string::npos,"Expected independent native sampler");
    const auto packedXml=mx::export_graph(packed,[&](std::string_view value){return value==id?"Albedo.stratumtexture":"ORM.stratumtexture";});
    const auto packedRoundTrip=mx::import_graph(packedXml,[&](std::string_view path){return path=="Albedo.stratumtexture"?id:maps;});
    check(sg::fragment(sg::lower(packedRoundTrip),true)==sg::fragment(packedProgram,true),"Packed channel round-trip changed the shader");
    auto invalidChannel=packed;invalidChannel["nodes"].back()["value"]["channel"]="x";
    rejects([&]{sg::lower(invalidChannel);});
    rejects([&]{mx::export_graph(preset,writeTexture);});
    rejects([&]{mx::import_graph(R"(<materialx version="1.39" xmlns:xi="http://www.w3.org/2001/XInclude"><xi:include href="any.mtlx"/></materialx>)",readTexture);});
    rejects([&]{mx::import_graph(R"(<!DOCTYPE materialx [<!ENTITY x SYSTEM "file:///private">]><materialx version="1.39"/>)",readTexture);});
    rejects([&]{mx::import_graph(R"(<materialx version="1.39"><standard_surface name="New" type="surfaceshader"><input name="coat" type="float" value="1"/></standard_surface></materialx>)",readTexture);});
    if(argc==2){const auto dir=std::filesystem::path(argv[1]);std::filesystem::create_directories(dir);
        size_t n=0;for(const auto& g:{empty,scalar,mixed,preset,white,saturate,pbr,packed}){const auto program=sg::lower(g);for(bool v:{false,true}){std::ofstream out(dir/(std::to_string(n)+(v?"-vk.frag":"-gl.frag")),std::ios::binary);out<<sg::fragment(program,v);out.close();check(bool(out),"Unable to write shader fixture");}++n;}}
    std::cout<<"PASS typed scalar/RGB IR, explicit promotions, reachable DAG, texture bindings, deterministic GLSL, legacy parity, invalid graphs\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
