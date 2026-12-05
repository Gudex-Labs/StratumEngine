#include <stratum/scene_shader.hpp>
#include "graph_program_cache.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
using namespace stratum::materials;
namespace sg=stratum::materials::shader;
using stratum::render::GraphProgramCache;
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
int main(int argc,char** argv){try{
    check(argc==2,"Expected scene shader path");std::ifstream f(argv[1],std::ios::binary);check(bool(f),"Missing scene template");std::string scene((std::istreambuf_iterator<char>(f)),{});
    Json g={{"version",1},{"nodes",Json::array({{{"id","out"},{"type","Output"},{"x",0},{"y",0},{"value",nullptr}},{{"id","t"},{"type","TextureSample"},{"x",0},{"y",0},{"value","1ee5caf0-35c0-4484-8133-ba4329b532c4:42"}}})},{"links",Json::array({{{"from","t"},{"to","out"},{"pin","Base Color"}}})}};
    const auto fragment=sg::scene_fragment(sg::lower(g),scene);
    check(fragment.find("stratumEvaluate(graphSample(uv))")!=std::string::npos,"Graph evaluation missing");
    check(fragment.find("vec4(materialBaseColor(vUv),1.0)")!=std::string::npos,"Scene graph hook missing");
    check(fragment.find("uMaterialTexture")==std::string::npos&&fragment.find("sunVisibility(n,diffuse)")!=std::string::npos,"Sampler/shadow contract");
    g["nodes"][1]["x"]=123;check(sg::scene_fragment(sg::lower(g),scene)==fragment,"Layout changed source");
    g["nodes"][1]["value"]="1ee5caf0-35c0-4484-8133-ba4329b532c4:43";check(sg::scene_fragment(sg::lower(g),scene)==fragment,"Texture identity changed code");
    auto pbr=g;pbr["nodes"].push_back({{"id","m"},{"type","Constant"},{"x",0},{"y",0},{"value",.75}});pbr["links"].push_back({{"from","m"},{"to","out"},{"pin","Metallic"}});
    const auto pbrSource=sg::scene_fragment(sg::lower(pbr),scene);
    check(pbrSource.find("stratumPbrShade(base.rgb,materialPbr(vUv)")!=std::string::npos&&pbrSource.find("uMaterialTexture")==std::string::npos,"GL PBR integration missing");
    check(fragment.find("StratumPbr")==std::string::npos,"Legacy fragment changed lighting");
    bool rejected=false;try{sg::scene_fragment(sg::lower(g),"void main() {}");}catch(...){rejected=true;}check(rejected,"Invalid template accepted");
    GraphProgramCache c;c.begin();for(size_t i=0;i<c.capacity;++i)c.entries.push_back({{std::to_string(i)},"shader"+std::to_string(i),0,i+1,c.batch});
    check(!c.victim(),"Current submission handles may not be evicted");c.begin();check(c.touch(*c.exact("0",0))==1,"Exact cache hit");check(c.victim()->handle!=1,"Pinned program selected as victim");
    auto* e=c.semantic("shader0",0);check(e!=nullptr&&!c.semantic("shader0",1),"Mapping must affect program key");
    for(int i=0;i<30;++i)c.remember(*e,"alias"+std::to_string(i));check(e->graphs.size()==16&&c.exact("alias29",0)==e&&!c.exact("alias0",0),"Alias cache must be bounded");
    std::cout<<"PASS scene shader hook, texture bindings, semantic cache, batch pinning and bounded aliases\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
