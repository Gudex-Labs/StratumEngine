#include "provider.hpp"
using namespace stratum::vkpreview;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(int argc,char** argv){try{
    check(argc==2,"gallery path required");Gallery g;auto count=g.load(argv[1]);auto a=g.render(960,600),b=g.render(800,520,true);
    check(count==53&&a.draws==count&&b.draws==count,"actual World -> RenderDemo draws");
    check(a.layers==6&&a.pixels.size()==6*256*256*4,"five real texture layers + white");
    check(a.vertices.size()>1000&&a.indices.size()>1000,"geometry");
    for(auto i:a.indices)check(i<a.vertices.size(),"index bounds");
    for(auto& v:a.vertices){check(std::abs(Length(v.v.normal)-1)<1e-4f,"normal");check(v.layer>=0&&v.layer<a.layers,"layer bounds");}
    check(a.vp!=b.vp,"projection changed");check(a.indices==b.indices&&a.pixels==b.pixels,"stable geometry and materials");
    const auto preview=g.materialPreview(STRATUM_WORLD_SPHERE,STRATUM_PREVIEW_BRICK,{.5f,.25f,1.f,1.f});
    check(preview.draws==1&&preview.layers==2,"material preview uses a real textured mesh");
    check(!preview.vertices.empty()&&preview.vertices[0].layer==1&&preview.vertices[0].worldMapped==1,"material preview shader binding");
    StratumDemoMaterialView camera{sizeof(camera),-130,32,350,0,0,-140,.03f};
    const auto view1=g.materialView(STRATUM_WORLD_CUBE,STRATUM_PREVIEW_BRICK,{1,1,1,1},camera);
    camera.yaw=20;camera.distance=500;camera.pan_x=20;
    const auto view2=g.materialView(STRATUM_WORLD_CUBE,STRATUM_PREVIEW_BRICK,{1,1,1,1},camera);
    check(view1.vp!=view2.vp&&view1.indices==view2.indices&&view1.pixels==view2.pixels,"material view camera changes projection not geometry");
    camera.pitch=90;bool rejected=false;try{g.materialView(STRATUM_WORLD_CUBE,0,{1,1,1,1},camera);}catch(const std::exception&){rejected=true;}check(rejected,"invalid material camera rejected");
    const auto again=g.render(960,600);check(again.indices==a.indices&&again.pixels==a.pixels&&again.draws==a.draws,"preview leaves scene intact");
    std::cout<<"PASS independent native material preview batch and unchanged scene\n";
    Provider p;StratumGraphicsCaps caps{sizeof(caps)};check(p.api.capabilities(&p,&caps)==STRATUM_WRONG_STATE,"no false capability claim");
    check(p.api.grid(&p,nullptr)==STRATUM_INVALID,"invalid grid rejected");
    // Native provider graph handles are bounded and scoped to one batch.
    using Json=stratum::materials::Json;
    Json graph={{"version",1},{"nodes",Json::array({{{"id","c"},{"type","Constant"},{"x",0},{"y",0},{"value",0}},{{"id","out"},{"type","Output"},{"x",0},{"y",0},{"value",nullptr}}})},{"links",Json::array({{{"from","c"},{"to","out"},{"pin","Base Color"}}})}};
    auto get=[&](uint32_t mapping,StratumRenderHandle& h){const auto text=graph.dump();return Provider::graphApi.get(&p,text.data(),static_cast<uint32_t>(text.size()),mapping,&h);};
    check(Provider::graphApi.begin_batch(&p)==STRATUM_OK,"Start graph batch");StratumRenderHandle first{};
    for(unsigned i=0;i<64;++i){graph["nodes"][0]["value"]=i/64.;StratumRenderHandle h{};check(get(0,h)==STRATUM_OK&&h,"Bounded graph admission");if(i==0)first=h;}
    graph["nodes"][0]["value"]=1.;StratumRenderHandle over{};check(get(0,over)==STRATUM_BUSY,"Reject over-capacity graph");
    graph["nodes"][0]["value"]=0.;graph["nodes"][0]["x"]=700;check(get(0,over)==STRATUM_OK&&over==first,"Semantic graph layout reuse at capacity");
    check(Provider::graphApi.begin_batch(&p)==STRATUM_OK,"New graph batch");graph["nodes"][0]["value"]=1.;check(get(0,over)==STRATUM_OK&&over!=first,"New graph batch releases borrowed handles");
    std::cout<<"PASS Vulkan graph admission, semantic reuse, capacity and batch lifetime\n";
    std::cout<<"PASS World -> RenderDemo -> Vulkan scene provider: "<<a.draws<<" draws, "<<a.vertices.size()<<" vertices, "<<a.layers<<" texture layers\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
