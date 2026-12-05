#include "graph_source.hpp"
#ifdef STRATUM_TEST_SHADERC
#include "graph_spirv.hpp"
#endif
#include <fstream>
#include <iostream>
#include <iterator>
using namespace stratum::materials;
namespace g=stratum::vkpreview::graph;
namespace sg=stratum::materials::shader;
static void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
static std::string read(const char* file){std::ifstream in(file,std::ios::binary);check(bool(in),"Cannot read shader template");std::string out((std::istreambuf_iterator<char>(in)),{});out.erase(std::remove(out.begin(),out.end(),'\r'),out.end());return out;}
static Json node(const char* id,const char* type,Json value){return {{"id",id},{"type",type},{"x",0},{"y",0},{"value",value}};}
static Json link(const char* from,const char* to,const char* pin){return {{"from",from},{"to",to},{"pin",pin}};}
int main(int argc,char** argv){try{
    check(argc==3,"Pass scene and lighting template paths");auto scene=read(argv[1]),lighting=read(argv[2]);
    const std::string id="1ee5caf0-35c0-4484-8133-ba4329b532c4:42";
    const auto graph=[](Json nodes,Json links){return Json{{"version",1},{"nodes",nodes},{"links",links}};};
    auto sample=graph(Json::array({node("sample","TextureSample",id),node("out","Output",nullptr)}),Json::array({link("sample","out","Base Color")}));
    auto multiply=sample;multiply["nodes"].push_back(node("factor","Constant",.5));multiply["nodes"].push_back(node("mul","Multiply",nullptr));multiply["links"]=Json::array({link("sample","mul","A"),link("factor","mul","B"),link("mul","out","Base Color")});
    auto preset=multiply;preset["nodes"][0]=node("sample","SurfacePreset","brick");
    auto vector=graph(Json::array({node("v","VectorParameter",{.1,.8,1.}),node("c","Constant",.5),node("add","Add",nullptr),node("inv","OneMinus",nullptr),node("out","Output",nullptr)}),Json::array({link("v","add","A"),link("c","add","B"),link("add","inv","Input"),link("inv","out","Base Color")}));
    auto scalar=graph(Json::array({node("s","ScalarParameter",.6),node("out","Output",nullptr)}),Json::array({link("s","out","Base Color")}));
    auto empty=graph(Json::array({node("out","Output",nullptr)}),Json::array());
    auto pbr=multiply;pbr["nodes"].push_back(node("metal","Constant",.75));pbr["nodes"].push_back(node("emit","VectorParameter",{.2,.1,0.}));pbr["links"].push_back(link("metal","out","Metallic"));pbr["links"].push_back(link("factor","out","Roughness"));pbr["links"].push_back(link("metal","out","Specular"));pbr["links"].push_back(link("factor","out","Ambient Occlusion"));pbr["links"].push_back(link("emit","out","Emissive Color"));
    auto packed=pbr;packed["version"]=2;
    packed["nodes"].push_back(node("rough","TextureChannel",{{"texture","1ee5caf0-35c0-4484-8133-ba4329b532c4:43"},{"channel","g"}}));
    for(auto& row:packed["links"])if(row.at("pin")=="Roughness")row["from"]="rough";
    const auto packedBody=g::body(sg::lower(packed));
    const auto packedFragment=g::fragment(scene,lighting,packedBody);
    check(packedFragment.find("graphMaterialSample(uv, 0)")!=std::string::npos,"Expected extra Vulkan texture slot");
#ifdef STRATUM_TEST_SHADERC
    check(g::compile(packedFragment).size()>5,"Multitexture Vulkan shader must compile");
#endif
    const auto pbrSource=g::fragment(scene,lighting,g::body(sg::lower(pbr)));check(pbrSource.find("stratumPbrShade(base,materialPbr(tex)")!=std::string::npos,"PBR scene hook missing");check(pbrSource.find("materialPbr(vec3 sampleColor)")!=std::string::npos,"PBR sampler interface");
    unsigned built=0;
    for(const auto& data:{sample,multiply,preset,vector,scalar,empty,pbr}){
        const auto body=g::body(sg::lower(data));const auto src=g::fragment(scene,lighting,body);
        check(src.find("vec3 base=tint.rgb*materialBaseColor(tex);")!=std::string::npos,"Missing native scene graph call");
        check(src.find("sampler2DArray albedo")!=std::string::npos&&src.find("sunVisibility(ndl)")!=std::string::npos&&src.find("matInfo.z == 3.0")!=std::string::npos,"Scene texture, shadow and diagnostics must be preserved");
        check(src.find("uMaterialTexture")==std::string::npos&&src.find("#include")==std::string::npos&&src.find(id)==std::string::npos,"Graph shader must be self-contained and not contain asset paths");
#ifdef STRATUM_TEST_SHADERC
        auto words=g::compile(src);check(words.size()>5&&words[0]==0x07230203u,"Shaderc SPIR-V contract");
#endif
        ++built;
    }
    const auto code=g::body(sg::lower(multiply));check(code.find("stratumEvaluate(sampleColor)")!=std::string::npos,"Texture sample not lowered");
    multiply["nodes"][0]["x"]=550;multiply["nodes"][0]["value"]="1ee5caf0-35c0-4484-8133-ba4329b532c4:43";
    check(g::body(sg::lower(multiply))==code,"Layout or texture ID changed semantic code");
    multiply["nodes"][2]["value"]=.7;check(g::body(sg::lower(multiply))!=code,"Expression edit did not change code");
    bool rejected=false;try{(void)g::fragment("void main() {}",lighting,code);}catch(...){rejected=true;}check(rejected,"Mismatched shader template accepted");
    std::cout<<"PASS Vulkan native scene graph source: "<<built<<" variants, stable semantics, lighting and texture array";
#ifdef STRATUM_TEST_SHADERC
    std::cout<<", actual shaderc SPIR-V compilation";
#endif
    std::cout<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
