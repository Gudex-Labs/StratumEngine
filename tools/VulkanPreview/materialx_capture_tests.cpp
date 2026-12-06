#include "provider.hpp"
#include <stratum/materialx_asset.hpp>
#include <set>
#ifdef STRATUM_MX_REFLECTION_TEST
#include "materialx_vk_bindings.hpp"
#endif
using namespace stratum::vkpreview;
namespace mx=stratum::materials::mxasset;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Images {uint64_t revision=1; unsigned reads=0;bool missingBase=false;std::array<std::array<uint8_t,4>,3> colors{{{220,30,10,255},{120,120,120,255},{128,128,255,255}}};};
static uint64_t STRATUM_CALL revision(void* p){return static_cast<Images*>(p)->revision;}
static StratumResult STRATUM_CALL image(void* p,const char* id,StratumTextureImageReply reply,void* user){auto& h=*static_cast<Images*>(p);const int i=std::string_view(id).back()-'1';if(i<0||i>2||(i==0&&h.missingBase))return STRATUM_NOT_FOUND;++h.reads;const uint32_t width=i==0?4:2,height=i==0?4:3;std::vector<uint8_t> px(width*height*4);for(size_t j=0;j<px.size();j+=4)std::copy(h.colors[i].begin(),h.colors[i].end(),px.begin()+j);const StratumTextureImage value{width,height,static_cast<uint32_t>(i==0?STRATUM_TEXTURE_SRGBA8:STRATUM_TEXTURE_LINEAR_RGBA8),static_cast<uint32_t>(px.size()),px.data()};return reply(user,&value);}
static const StratumTextureImageFunctions images{revision,image};
static const std::string mapped=R"MX(<materialx version="1.39">
  <image name="base_tex" type="color3"><input name="file" type="filename" value="1ee5caf0-35c0-4484-8133-ba4329b532c4:1"/></image>
  <image name="rough_tex" type="float"><input name="file" type="filename" value="1ee5caf0-35c0-4484-8133-ba4329b532c4:2"/></image>
  <image name="normal_tex" type="vector3"><input name="file" type="filename" value="1ee5caf0-35c0-4484-8133-ba4329b532c4:3"/></image>
  <normalmap name="normal_map" type="vector3"><input name="in" type="vector3" nodename="normal_tex"/><input name="scale" type="float" value="0.8"/></normalmap>
  <standard_surface name="surface" type="surfaceshader">
    <input name="base_color" type="color3" nodename="base_tex"/>
    <input name="specular_roughness" type="float" nodename="rough_tex"/>
    <input name="normal" type="vector3" nodename="normal_map"/>
    <input name="metalness" type="float" value="0.7"/>
  </standard_surface>
  <surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial>
</materialx>)MX";

using World=stratum::world::World;
using Json=stratum::world::Json;
static StratumResult STRATUM_CALL visit(void* p,StratumWorldVisitor fn,void* out) noexcept {try{return static_cast<World*>(p)->visit(fn,out);}catch(...){return STRATUM_FAILED;}}
static StratumResult STRATUM_CALL brush(void* p,StratumWorldBrushReply fn,void* out) noexcept {try{return static_cast<World*>(p)->brush_mesh(fn,out);}catch(...){return STRATUM_FAILED;}}
static StratumResult STRATUM_CALL material(void* p,uint64_t id,uint32_t* out) noexcept {try{return static_cast<World*>(p)->preview_material(id,out);}catch(...){return STRATUM_FAILED;}}
static const StratumWorldFunctions worldApi{nullptr,visit};
static const StratumWorldBrushFunctions brushApi{brush};
static StratumResult STRATUM_CALL surfaces(void* p,StratumBrushSurfaceReply fn,void* out) noexcept {try{return static_cast<World*>(p)->brush_surface_batches(fn,out);}catch(...){return STRATUM_FAILED;}}
static const StratumBrushSurfaceFunctions surfaceApi{surfaces};
static const StratumWorldPreviewMaterialFunctions materialApi{material};
static StratumResult STRATUM_CALL meshTexture(void* p,uint64_t id,char* out,uint32_t n) noexcept {try{return static_cast<World*>(p)->mesh_texture(id,out,n);}catch(...){return STRATUM_FAILED;}}
static StratumResult STRATUM_CALL surfaceTexture(void* p,uint64_t serial,uint32_t index,char* out,uint32_t n) noexcept {try{return static_cast<World*>(p)->surface_texture(serial,index,out,n);}catch(...){return STRATUM_FAILED;}}
static const StratumWorldTextureFunctions refs{meshTexture,surfaceTexture};
static StratumResult STRATUM_CALL meshLink(void* p,uint64_t id,char* out,uint32_t n) noexcept {try{return static_cast<World*>(p)->mesh_material_link(id,out,n);}catch(...){return STRATUM_FAILED;}}
static StratumResult STRATUM_CALL surfaceLink(void* p,uint64_t serial,uint32_t index,char* out,uint32_t n) noexcept {try{return static_cast<World*>(p)->surface_material_link(serial,index,out,n);}catch(...){return STRATUM_FAILED;}}
static const StratumWorldMaterialLinkFunctions links{meshLink,surfaceLink};

struct SceneAssets {uint64_t revision=1;unsigned reads=0;std::map<std::string,std::string> reports;};
static uint64_t STRATUM_CALL assetRevision(void* p){return static_cast<SceneAssets*>(p)->revision;}
static StratumResult STRATUM_CALL legacyAsset(void*,const char*,StratumMaterialValue*){return STRATUM_NOT_FOUND;}
static StratumResult STRATUM_CALL mxAsset(void* p,const char* id,StratumMaterialXReportReply reply,void* user){auto& s=*static_cast<SceneAssets*>(p);++s.reads;auto it=s.reports.find(id);return it==s.reports.end()?STRATUM_NOT_FOUND:reply(user,it->second.data(),static_cast<uint32_t>(it->second.size()));}
static const StratumMaterialAssetFunctions sceneLegacy{assetRevision,legacyAsset};
static const StratumMaterialXAssetFunctions sceneAssets{assetRevision,mxAsset};
static void sceneCapture(mx::Library& lib,const nlohmann::json& report){
    Images h;World world;SceneAssets assets;
    const std::string project="1ee5caf0-35c0-4484-8133-ba4329b532c4",red=project+":4",other=project+":5";
    auto alternate=mapped;const auto pos=alternate.find("value=\"0.7\"");check(pos!=std::string::npos,"Fixture metalness");alternate.replace(pos,11,"value=\"0.1\"");
    assets.reports.emplace(red,report.dump());assets.reports.emplace(other,lib.generate(alternate).dump());
    Gallery gallery;gallery.attach([&](const char* name,uint32_t version,StratumService& out)->StratumResult{
        auto bind=[&](const auto& api,void* context){out={sizeof(out),version,&api,context,sizeof(api)};return STRATUM_OK;};
        const std::string_view id(name);
        if(version==2&&id==STRATUM_TEXTURE_ASSET_ID)return bind(images,&h);
        if(version!=1)return STRATUM_NOT_FOUND;
        if(id==STRATUM_WORLD_ID)return bind(worldApi,&world);
        if(id==STRATUM_WORLD_BRUSH_ID)return bind(brushApi,&world);
        if(id==STRATUM_WORLD_BRUSH_SURFACE_ID)return bind(surfaceApi,&world);
        if(id==STRATUM_WORLD_PREVIEW_MATERIAL_ID)return bind(materialApi,&world);
        if(id==STRATUM_WORLD_TEXTURE_ID)return bind(refs,&world);
        if(id==STRATUM_WORLD_MATERIAL_LINK_ID)return bind(links,&world);
        if(id==STRATUM_MATERIAL_ASSET_SERVICE_ID)return bind(sceneLegacy,&assets);
        if(id==STRATUM_MATERIALX_ASSET_SERVICE_ID)return bind(sceneAssets,&assets);
        return STRATUM_NOT_FOUND;
    });
    world.request("new",{{"project",project},{"id","aabbccdd-0000-4000-8000-000000000002"},{"name","MaterialX scene"}});
    auto create=[&](const char* name,const std::string& material,float x){
        const auto id=world.request("create",{{"name",name},{"primitive","cube"}}).at("affected").get<uint64_t>();
        world.request("transform",{{"id",id},{"position",{x,0,0}}});
        if(!material.empty())world.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"materialAsset",material}}}});
        return id;
    };
    const auto firstId=create("MX first",red,-200),secondId=create("MX second",red,0),controlId=create("Legacy","",200);(void)controlId;
    const auto brushId=world.request("create",{{"name","MX Brush"},{"components",{{"brush",{{"primitive","box"},{"size",{180,180,180}},{"segments",16},{"operation","add"}}}}}}).at("affected").get<uint64_t>();
    world.request("transform",{{"id",brushId},{"position",{0,300,0}}});
    world.request("brushSurface",{{"id",brushId},{"face",2},{"surface",{{"preset","none"},{"tint",{.5,.5,.5}},{"repeat",{2,3}},{"offset",{.2,.3}},{"rotation",20},{"materialAsset",other}}}});
    StratumDemoFrame f{sizeof(f),640,360,640,360,STRATUM_LIT,0,0,1};
    StratumDemoViewport v{sizeof(v),{sizeof(StratumDemoCamera),{-420,-540,305},{0,0,58},305},{0,0,1},51,1};
    auto submit=[&](){++f.tag;return gallery.submit(f,v);};
    const auto snapshot=world.request("export",Json::object());const auto initial=submit();
    check(initial.mxDraws.size()==3&&initial.draws>3&&assets.reads==2,"Mixed scene captures three draws and two reports");
    check(initial.mxDraws[0].report==initial.mxDraws[1].report&&initial.mxDraws[0].draw.model!=initial.mxDraws[1].draw.model,"Same shader, independent object transforms");
    check(initial.mxDraws[2].report!=initial.mxDraws[0].report,"Brush material report independent");
    std::set<int32_t> tagged;uint32_t total=0;
    for(const auto& range:initial.ranges){check(range.first==total&&range.count>0,"Contiguous shadow and diagnostic ranges");total+=range.count;if(range.mxDraw>=0){check(tagged.insert(range.mxDraw).second,"No coalescing of MaterialX ranges");check(range.count==initial.mxDraws.at(range.mxDraw).draw.indices.size(),"Shadow geometry preserved");}}
    check(tagged.size()==3&&total==initial.indices.size(),"All geometry included in shadow pass");
    for(const auto& packet:initial.mxDraws)for(const auto& [name,img]:packet.draw.samplers){(void)name;check(std::find(initial.textures.begin(),initial.textures.end(),img)!=initial.textures.end(),"All scene samplers in shared image cache");}
    const auto reads=h.reads;v.camera.eye[0]-=40;const auto moved=submit();check(moved.vp!=initial.vp&&moved.mxDraws[0].report==initial.mxDraws[0].report&&h.reads==reads&&assets.reads==2,"Camera reuses report and textures");
    h.colors[0]={10,30,220,255};++h.revision;const auto reimport=submit();check(reimport.mxDraws[0].draw.samplers.at("base_tex_file")->data[0]==10&&initial.mxDraws[0].draw.samplers.at("base_tex_file")->data[0]==220&&reimport.mxDraws[0].report==initial.mxDraws[0].report,"Live texture refresh retains report and old capture lifetime");
    check(world.request("export",Json::object())==snapshot,"Texture updates do not change level");
    world.request("component",{{"id",secondId},{"key","mesh"},{"action","update"},{"values",{{"materialAsset",other}}}});
    const auto distinct=submit();check(distinct.mxDraws[0].report!=distinct.mxDraws[1].report&&distinct.mxDraws[1].report==distinct.mxDraws[2].report,"Independent material bindings");
    world.request("undo",Json::object());const auto undone=submit();check(undone.mxDraws[0].report==undone.mxDraws[1].report,"Undo MaterialX link");
    f.mode=STRATUM_NORMALS;const auto normals=submit();check(normals.mxDraws.empty()&&normals.draws==initial.draws&&normals.indices.size()==initial.indices.size(),"Diagnostic geometry retained");f.mode=STRATUM_LIT;
    const auto exported=world.request("export",Json::object());world.request("load",{{"project",project},{"scene",exported.at("scene")}});check(submit().mxDraws.size()==3,"MaterialX links survive level reload");
    h.missingBase=true;++h.revision;check(submit().mxDraws.empty(),"Missing image rejects MaterialX draw");
    h.missingBase=false;++h.revision;check(submit().mxDraws.size()==3,"Restored image recovered");
    assets.reports.erase(red);++assets.revision;const auto missing=submit();check(missing.mxDraws.size()==1&&missing.draws==initial.draws,"Missing material explicitly falls back, other draws survive");
    assets.reports.emplace(red,report.dump());++assets.revision;check(submit().mxDraws.size()==3,"Restored material recovered");
    (void)firstId;
    std::cout<<"PASS MaterialX mixed Vulkan scene capture: 3 draws, 2 reports, 3 independent textures, shadow ranges, camera, reimport, undo and reload\n";
}

int main(int argc,char** argv){try{
 check(argc==2,"MaterialX library root required");mx::Library lib(argv[1]);const auto report=lib.generate(mapped);Images h;Gallery gallery;
 gallery.attach([&](const char* id,uint32_t ver,StratumService& out)->StratumResult{if(std::string_view(id)==STRATUM_TEXTURE_ASSET_ID&&ver==2){out={sizeof(out),2,&images,&h,sizeof(images)};return STRATUM_OK;}return STRATUM_NOT_FOUND;});
 const auto first=gallery.materialXPreview(STRATUM_WORLD_SPHERE,report.dump(),nullptr);check(first.samplers.size()==5&&!first.vertices.empty()&&!first.indices.empty(),"Three independently captured texture resources and geometry");
 const auto env=first.samplers.at("u_envRadiance"),diffuse=first.samplers.at("u_envIrradiance");
 check(env!=diffuse&&env->format==STRATUM_RGBA16F&&diffuse->format==STRATUM_RGBA16F&&env->width==64&&env->height==32&&env->mipmaps&&!diffuse->mipmaps&&env->data!=diffuse->data,"Independent HDR radiance and irradiance resources");
 const auto base=first.samplers.at("base_tex_file"),rough=first.samplers.at("rough_tex_file"),normal=first.samplers.at("normal_tex_file");
 check(base!=rough&&rough!=normal&&base->width==4&&rough->width==2&&rough->height==3&&base->data[0]==220&&rough->data[0]==120&&normal->data[2]==255,"Resource IDs, dimensions and channels");
 for(const auto& v:first.vertices){check(std::abs(Length(v.tangent)-1.f)<.001f&&std::abs(Length(v.bitangent)-1.f)<.001f&&std::abs(Dot(v.base.normal,v.tangent))<.001f,"Valid tangent basis");}
 const unsigned reads=h.reads;StratumDemoMaterialView view{sizeof(view),-90,30,350,0,0,-130,.03f};const auto moved=gallery.materialXPreview(STRATUM_WORLD_CUBE,report.dump(),&view);
 check(moved.samplers==first.samplers&&h.reads==reads&&moved.indices.size()!=first.indices.size(),"Camera/geometry changes must retain textures");
 h.colors[0]={10,30,220,255};++h.revision;const auto updated=gallery.materialXPreview(STRATUM_WORLD_SPHERE,report.dump(),nullptr);
 check(updated.samplers.at("u_envRadiance")==env&&updated.samplers.at("u_envIrradiance")==diffuse,"Environment images survive texture Reimport");
 check(updated.samplers.at("base_tex_file")->data[0]==10&&base->data[0]==220&&updated.samplers.at("base_tex_file")!=base,"Revision refresh and retained capture lifetime");
 auto invalid=view;invalid.pitch=90;bool rejected=false;try{(void)gallery.materialXPreview(STRATUM_WORLD_CUBE,report.dump(),&invalid);}catch(...){rejected=true;}check(rejected,"Invalid camera rejected");
 check(gallery.materialXPreview(STRATUM_WORLD_SPHERE,report.dump(),nullptr).samplers==updated.samplers,"Rejected capture must not poison next draw");
 sceneCapture(lib,report);
 std::cout<<"PASS MaterialX native capture: independent images, tangent basis, cache, revision, camera rejection\n";
#ifdef STRATUM_MX_REFLECTION_TEST
 unsigned samplers=0,blocks=0;bool metal=false,strength=false,cascadeBuffer=false,cascadeMap=false;
 for(const auto stage:{shaderc_vertex_shader,shaderc_fragment_shader}){
  const bool vert=stage==shaderc_vertex_shader;const auto& vk=report.at("vulkan");const auto& stageInterface=vk.at(vert?"vertexInterface":"fragmentInterface");
  const auto words=mxvk::compile(vk.at(vert?"vertex":"fragment").get<std::string>(),stage);mxvk::Reflection reflected(words);
  for(const auto* b:reflected.bindings()){
   check(b->count==1,"Reflected descriptor count");
   if(b->set==1){
    check(!vert,"Cascade resources are fragment-only");
    if(b->binding==1){check(b->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER&&b->block.size==448,"Reflected cascade block");cascadeBuffer=true;}
    else{check(b->binding==2&&b->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER&&b->image.dim==SpvDim2D&&b->image.arrayed,"Reflected cascade array");cascadeMap=true;}
    continue;
   }
   check(b->set==0,"Reflected MaterialX descriptor set");
   if(b->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER){const auto resource=mxvk::imageFor(report,stageInterface,mxvk::name(b->name),first);check(resource==first.samplers.at(b->name),"Reflected sampler resolves stable ID");++samplers;}
   else if(b->descriptor_type==SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER){++blocks;const auto bytes=mxvk::uniformBytes(b->block,stageInterface,first);for(uint32_t i=0;i<b->block.member_count;++i){const auto& m=b->block.members[i];const auto name=mxvk::name(m.name);if(name=="surface_metalness"||name=="normal_map_scale"){float v{};std::memcpy(&v,bytes.data()+m.offset,4);check(std::abs(v-(name=="surface_metalness"?.7f:.8f))<.0001f,"Reflected MaterialX value offset");metal|=name=="surface_metalness";strength|=name=="normal_map_scale";}}}
   else throw std::runtime_error("Unexpected reflected descriptor");
  }
 }
 check(samplers==5&&blocks==4&&metal&&strength&&cascadeBuffer&&cascadeMap,"Expected authored textures, HDR environment, cascades and reflected material values");std::cout<<"PASS real Shaderc/SPIRV-Reflect: material resources, cascaded lighting and reflected values\n";
#endif
 return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
