#include "provider.hpp"
using namespace stratum::vkpreview;
using World=stratum::world::World;
using Json=stratum::world::Json;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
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
struct MaterialFixture {std::string id;uint64_t revision=1;bool present=true;unsigned reads=0;StratumMaterialValue value{};std::string graph;};
static uint64_t STRATUM_CALL materialRevision(void* p){return static_cast<MaterialFixture*>(p)->revision;}
static StratumResult STRATUM_CALL getMaterial(void* p,const char* id,StratumMaterialValue* out){auto& m=*static_cast<MaterialFixture*>(p);++m.reads;if(!m.present||m.id!=id)return STRATUM_NOT_FOUND;*out=m.value;return STRATUM_OK;}
static const StratumMaterialAssetFunctions linkedAssets{materialRevision,getMaterial};
static StratumResult STRATUM_CALL getGraph(void* p,const char* id,StratumMaterialGraphReply reply,void* context){auto& m=*static_cast<MaterialFixture*>(p);if(!m.present||m.id!=id||m.graph.empty())return STRATUM_NOT_FOUND;return reply(context,m.graph.data(),static_cast<uint32_t>(m.graph.size()));}
static const StratumMaterialGraphAssetFunctions graphAssets{getGraph};
struct TextureFixture {std::string id;uint64_t revision=1;bool present=true;unsigned reads=0;std::vector<uint8_t> pixels=std::vector<uint8_t>(STRATUM_TEXTURE_BYTES,255);};
static uint64_t STRATUM_CALL textureRevision(void* p){return static_cast<TextureFixture*>(p)->revision;}
static StratumResult STRATUM_CALL texture(void* p,const char* id,StratumTextureReply cb,void* user){auto& t=*static_cast<TextureFixture*>(p);++t.reads;if(!t.present||t.id!=id)return STRATUM_NOT_FOUND;return cb(user,t.pixels.data(),STRATUM_TEXTURE_BYTES);}
static const StratumTextureAssetFunctions textureApi{textureRevision,texture};
int main(int argc,char** argv){try{
    check(argc==2,"gallery path required");World world;size_t queries=0;
    const auto root=std::filesystem::path(argv[1]);std::ifstream mf(root/"Source Lighting Gallery.stratum"),sf(root/"Maps/Untitled.stratumscene");const auto manifest=Json::parse(mf),level=Json::parse(sf);
    bool textureServiceAvailable=true;
    TextureFixture tex;tex.id=manifest.at("id").get<std::string>()+":999";for(size_t i=0;i<tex.pixels.size();i+=4){tex.pixels[i]=220;tex.pixels[i+1]=uint8_t((i/4)%256);tex.pixels[i+2]=20;}
    MaterialFixture mat;mat.id=manifest.at("id").get<std::string>()+":1000";mat.value={0,{1,1,1,1},{}};std::copy(tex.id.begin(),tex.id.end(),mat.value.texture);
    Gallery provider;provider.attach([&](const char* id,uint32_t version,StratumService& out){
        if(version!=1)return STRATUM_NOT_FOUND;
        ++queries;
        if(std::string_view(id)==STRATUM_WORLD_ID)out={sizeof(out),1,&worldApi,&world,sizeof(worldApi)};
        else if(std::string_view(id)==STRATUM_WORLD_BRUSH_ID)out={sizeof(out),1,&brushApi,&world,sizeof(brushApi)};
        else if(std::string_view(id)==STRATUM_WORLD_BRUSH_SURFACE_ID)out={sizeof(out),1,&surfaceApi,&world,sizeof(surfaceApi)};
        else if(std::string_view(id)==STRATUM_WORLD_TEXTURE_ID)out={sizeof(out),1,&refs,&world,sizeof(refs)};
        else if(std::string_view(id)==STRATUM_TEXTURE_ASSET_ID&&textureServiceAvailable)out={sizeof(out),1,&textureApi,&tex,sizeof(textureApi)};
        else if(std::string_view(id)==STRATUM_WORLD_MATERIAL_LINK_ID)out={sizeof(out),1,&links,&world,sizeof(links)};
        else if(std::string_view(id)==STRATUM_MATERIAL_ASSET_SERVICE_ID)out={sizeof(out),1,&linkedAssets,&mat,sizeof(linkedAssets)};
        else if(std::string_view(id)==STRATUM_MATERIAL_GRAPH_ASSET_ID)out={sizeof(out),1,&graphAssets,&mat,sizeof(graphAssets)};
        else if(std::string_view(id)==STRATUM_WORLD_PREVIEW_MATERIAL_ID)out={sizeof(out),1,&materialApi,&world,sizeof(materialApi)};
        else return STRATUM_NOT_FOUND;
        return STRATUM_OK;
    });
    StratumDemoFrame f{sizeof(f),640,360,640,360,STRATUM_LIT,0,0,1};
    StratumDemoViewport v{sizeof(v),{sizeof(StratumDemoCamera),{-420,-540,305},{0,0,58},305},{0,0,1},51,1};
    auto submit=[&](){++f.tag;return provider.submit(f,v);};
    check(submit().draws>0,"no open level draws fallback scene");
    world.request("new",{{"project",manifest.at("id")},{"id","aabbccdd-0000-4000-8000-000000000002"},{"name","Shared World"}});
    auto empty=submit();check(empty.draws==0&&empty.vertices.empty()&&empty.grid,"new blank level");
    const auto id=world.request("create",{{"name","Cube"},{"primitive","cube"}}).at("affected").get<uint64_t>();
    auto before=submit();check(before.draws==1&&before.layers==1&&!before.indices.empty(),"creation reflected in provider");
    world.request("transform",{{"id",id},{"position",{300,200,100}}});auto moved=submit();
    check(moved.indices==before.indices&&moved.vertices[0].v.position!=before.vertices[0].v.position,"shared World transform reflected");
    world.request("undo",Json::object());auto restored=submit();check(restored.vertices[0].v.position==before.vertices[0].v.position,"undo reflected");
    world.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"previewMaterial","brick"}}}});
    auto textured=submit();check(textured.layers==2&&textured.pixels!=before.pixels,"material update reflected");
    f.mode=STRATUM_WIREFRAME;auto wire=submit();check(wire.layers==1&&wire.vertices[0].unlit==1&&wire.indices==before.indices,"wire submission");
    f.mode=STRATUM_UNLIT;auto unlit=submit();check(unlit.layers==2&&unlit.vertices[0].unlit==1,"unlit submission");
    f.mode=STRATUM_NORMALS;auto normals=submit();check(normals.indices==before.indices&&normals.vertices[0].unlit==2,"normals diagnostic submission");
    f.mode=STRATUM_DEPTH;auto depth=submit();check(depth.indices==before.indices&&depth.vertices[0].unlit==3,"depth diagnostic submission");
    const auto unchanged=world.request("get",Json::object());
    for(unsigned step:{1u,5u,10u,25u,50u,100u,250u,500u,1000u,2500u,5000u}){
        world.request("grid",{{"step",step}});check(submit().gridStep==float(step),"World display grid propagated");
    }
    check(world.request("get",Json::object())==unchanged,"display grid must not edit or dirty the level");
    world.request("grid",{{"step",50}});
    f.mode=STRATUM_LIT;
    const auto oldScene=world.request("export",Json::object());
    world.request("materialPreview",{{"id",id},{"preset","none"},{"tint",{1,1,1,1}},{"texture",tex.id}});
    const auto hovered=submit();check(hovered.layers==2&&hovered.pixels[256*256*4]==220&&hovered.vertices[0].worldMapped==0,"Imported hover native UV and pixels");
    check(world.request("export",Json::object())==oldScene,"Hover not serialized");
    world.request("materialPreview",Json::object());
    world.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"previewMaterial","none"},{"texture",tex.id},{"tint",{1,1,1,1}}}}});
    const auto imported=submit();check(imported.pixels==hovered.pixels&&tex.reads==1,"Shared resource cache and assignment");
    // Camera-enabled Material Editor requests use the same imported texture service
    // and a separate RenderDemo instance, without perturbing the scene provider.
    {
        Gallery preview;preview.attach([&](const char* name,uint32_t version,StratumService& out){
            if(version==1&&std::string_view(name)==STRATUM_TEXTURE_ASSET_ID){out={sizeof(out),1,&textureApi,&tex,sizeof(textureApi)};return STRATUM_OK;}return STRATUM_NOT_FOUND;
        });
        const auto scene=world.request("export",Json::object());
        StratumDemoMaterialView view{sizeof(view),-130,32,350,0,0,-140,.03f};
        const auto sample=preview.materialView(STRATUM_WORLD_CUBE,0,{1,1,1,1},view,tex.id.c_str());
        check(sample.draws==1&&sample.layers==2&&sample.pixels==imported.pixels&&sample.vertices[0].worldMapped==0,"Camera preview samples actual imported texture");
        view.yaw=40;view.background=.2f;
        const auto rotated=preview.materialView(STRATUM_WORLD_CUBE,0,{1,1,1,1},view,tex.id.c_str());
        check(rotated.vp!=sample.vp&&rotated.pixels==sample.pixels&&rotated.indices==sample.indices&&rotated.clear[0]==.2f,"Camera changes do not replace image or mesh");
        tex.present=false;++tex.revision;const auto fallback=preview.materialView(STRATUM_WORLD_CUBE,0,{1,1,1,1},view,tex.id.c_str());check(fallback.pixels!=sample.pixels,"Preview observes deleted asset");
        tex.present=true;++tex.revision;check(preview.materialView(STRATUM_WORLD_CUBE,0,{1,1,1,1},view,tex.id.c_str()).pixels==sample.pixels,"Preview observes restored asset");
        check(world.request("export",Json::object())==scene&&submit().pixels==imported.pixels,"Preview isolated from scene and serialization");
    }
    textureServiceAvailable=false;
    bool serviceDenied=false;try{(void)submit();}catch(const std::exception&){serviceDenied=true;}
    check(serviceDenied,"Missing texture service must not masquerade as missing asset");
    textureServiceAvailable=true;check(submit().pixels==imported.pixels,"Service recovery reloads the real texture");
    tex.present=false;++tex.revision;auto missing=submit();check(missing.layers==2&&missing.pixels!=imported.pixels,"Missing texture fallback");
    tex.present=true;++tex.revision;check(submit().pixels==imported.pixels,"Texture restored after registry refresh");
    world.request("undo",Json::object());check(submit().pixels!=imported.pixels,"Imported assignment undo");
    world.request("redo",Json::object());check(submit().pixels==imported.pixels,"Imported assignment redo");
    world.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"materialAsset",mat.id}}}});
    auto linked=submit();check(linked.pixels==imported.pixels&&mat.reads==1,"Linked mesh samples saved material");
    (void)submit();check(mat.reads==1,"Linked material cached across frames");
    const auto linkedScene=world.request("export",Json::object());
    mat.value.texture[0]=0;mat.value.preset=2;++mat.revision;
    auto changed=submit();check(changed.pixels!=linked.pixels&&changed.vertices[0].worldMapped==1,"Saved asset refreshes preset without World edit");
    check(world.request("export",Json::object())==linkedScene,"Asset revision does not mutate level");
    mat.present=false;++mat.revision;auto gone=submit();check(gone.pixels!=changed.pixels,"Missing material fallback");
    mat.present=true;mat.value.preset=0;std::copy(tex.id.begin(),tex.id.end(),mat.value.texture);++mat.revision;
    check(submit().pixels==linked.pixels,"Restored material invalidates negative cache");
    world.request("materialPreview",{{"id",id},{"preset","brick"},{"tint",{1,1,1,1}}});check(submit().pixels==changed.pixels,"Transient hover overrides linked asset");world.request("materialPreview",Json::object());
    world.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"previewMaterial","brick"}}}});
    char ref[64]{};check(world.mesh_material_link(id,ref,sizeof(ref))==STRATUM_OK&&!*ref,"Direct edit detaches material link");
    world.request("undo",Json::object());check(submit().pixels==linked.pixels,"Undo restores linked assignment");
    const auto second=world.request("create",{{"name","Linked second cube"},{"primitive","cube"}}).at("affected").get<uint64_t>();
    world.request("component",{{"id",second},{"key","mesh"},{"action","update"},{"values",{{"materialAsset",mat.id}}}});
    const auto dual=submit();check(dual.draws==2,"Two objects share a material resource");
    const auto dualScene=world.request("export",Json::object());
    mat.value.tint[0]=.25f;++mat.revision;
    const auto recolored=submit();check(recolored.vertices.size()==dual.vertices.size()&&recolored.indices==dual.indices,"Color refresh preserves geometry");
    for(size_t k=0;k<dual.vertices.size();++k)check(recolored.vertices[k].v.color[0]<dual.vertices[k].v.color[0],"Every linked mesh vertex uses updated tint");
    check(world.request("export",Json::object())==dualScene,"Multiple linked meshes do not change level on save");
    mat.value.tint[0]=1;++mat.revision;
    world.request("destroy",{{"id",second}});
    world.request("destroy",{{"id",id}});check(submit().vertices.empty(),"deletion reflected");
    const auto wall=world.request("create",{{"name","Wall"},{"components",{{"brush",{{"primitive","box"},{"size",{200,200,200}},{"operation","add"},{"segments",16}}}}}}).at("affected").get<uint64_t>();
    f.mode=STRATUM_LIT;const auto plain=submit();check(plain.draws==1&&plain.layers==1,"Legacy brush draw");
    const Json surface={{"preset","brick"},{"tint",{1,.5,.25}},{"repeat",{2,3}},{"offset",{.25,.5}},{"rotation",90}};
    world.request("brushSurface",{{"id",wall},{"face",1},{"surface",surface}});
    const auto painted=submit();check(painted.draws==2&&painted.layers==2&&painted.indices.size()==plain.indices.size(),"Surface batches submitted, not duplicate geometry");
    size_t paintedCount=0;for(const auto& item:painted.vertices)if(item.layer>0){++paintedCount;check(item.worldMapped==0&&item.v.normal[2]>.99f,"Use per-face mesh UVs rather than triplanar");}
    check(paintedCount>0&&paintedCount<painted.vertices.size(),"Only assigned face textured");
    world.request("undo",Json::object());check(submit().draws==1,"Undo returns legacy batch");
    world.request("redo",Json::object());check(submit().draws==2,"Redo reuploads textured batches");
    auto face=surface;face["preset"]="none";face["texture"]=tex.id;face["materialAsset"]=mat.id;
    world.request("brushSurface",{{"id",wall},{"face",1},{"surface",face}});
    auto externalFace=submit();check(externalFace.layers==2&&externalFace.pixels==imported.pixels&&externalFace.indices.size()==plain.indices.size(),"Imported brush surface pixels, same geometry");
    const auto saved=world.request("export",Json::object()).at("scene");
    mat.value.texture[0]=0;mat.value.preset=2;++mat.revision;auto faceUpdated=submit();check(faceUpdated.pixels!=externalFace.pixels&&faceUpdated.indices==externalFace.indices,"Linked face updates without remeshing");
    check(world.request("export",Json::object()).at("scene")==saved,"Face UVs and links unchanged by asset save");
    mat.value.preset=0;std::copy(tex.id.begin(),tex.id.end(),mat.value.texture);++mat.revision;
    world.request("load",{{"project",manifest.at("id")},{"scene",saved}});check(submit().pixels==externalFace.pixels,"Texture ID roundtrip");
    // Saved graphs reach actual Vulkan submission ranges, not the compatible tint.
    Json graph={{"version",1},{"nodes",Json::array({{{"id","t"},{"type","TextureSample"},{"x",0},{"y",0},{"value",tex.id}},{{"id","c"},{"type","Constant"},{"x",0},{"y",0},{"value",.5}},{{"id","m"},{"type","Multiply"},{"x",0},{"y",0},{"value",nullptr}},{{"id","out"},{"type","Output"},{"x",0},{"y",0},{"value",nullptr}}})},{"links",Json::array({{{"from","t"},{"to","m"},{"pin","A"}},{{"from","c"},{"to","m"},{"pin","B"}},{{"from","m"},{"to","out"},{"pin","Base Color"}}})}};
    mat.graph=graph.dump();mat.value.tint[0]=mat.value.tint[1]=mat.value.tint[2]=.5f;++mat.revision;
    const auto graphScene=world.request("export",Json::object());const auto graphBatch=submit();
    check(graphBatch.graphSources.size()==1&&graphBatch.indices==externalFace.indices,"Graph submission preserves Brush indices");
    uint32_t count=0,graphCount=0;for(const auto& range:graphBatch.ranges){check(range.first==count&&range.count&&range.program<=1,"Graph draw range coverage");count+=range.count;if(range.program)graphCount+=range.count;}
    check(count==graphBatch.indices.size()&&graphCount>0&&graphCount<count,"Mixed graph and descriptor ranges");
    for(const auto& v:graphBatch.vertices)if(v.layer>0)check(v.worldMapped==0&&v.v.color[0]==1.f,"Graph uses native Brush UV and no baked descriptor tint");
    graph["nodes"][1]["value"]=.25;mat.graph=graph.dump();mat.value.tint[0]=mat.value.tint[1]=mat.value.tint[2]=.25f;++mat.revision;
    const auto graphChanged=submit();check(graphChanged.graphSources!=graphBatch.graphSources&&graphChanged.indices==graphBatch.indices&&graphChanged.pixels==graphBatch.pixels,"Material expression changes only graph program");
    check(world.request("export",Json::object())==graphScene,"Graph update preserves scene and UV");
    f.mode=STRATUM_WIREFRAME;check(submit().graphSources.empty(),"Wireframe bypasses graph shader");f.mode=STRATUM_LIT;
    Gallery graphPreview;graphPreview.attach([&](const char* name,uint32_t version,StratumService& out){if(version==1&&std::string_view(name)==STRATUM_TEXTURE_ASSET_ID){out={sizeof(out),1,&textureApi,&tex,sizeof(textureApi)};return STRATUM_OK;}return STRATUM_NOT_FOUND;});
    StratumDemoMaterialView view{sizeof(view),-130,32,350,0,0,-140,.03f};
    const auto preview=graphPreview.graphView(STRATUM_WORLD_CUBE,0,{.25f,.25f,.25f,1},&view,tex.id.c_str(),mat.graph);
    check(preview.graphSources==graphChanged.graphSources&&preview.ranges.size()==1&&preview.ranges[0].program==1,"Unsaved graph preview uses same program");
    check(graphPreview.materialView(STRATUM_WORLD_CUBE,0,{1,1,1,1},view,tex.id.c_str()).graphSources.empty(),"Descriptor preview after graph clears borrowed handles");
    std::cout<<"PASS Vulkan mixed graph/descriptor ranges, graph asset revision, Brush UV, wireframe and graph preview\n";
    mat.graph.clear();mat.value.tint[0]=mat.value.tint[1]=mat.value.tint[2]=1;++mat.revision;
    world.request("unload",Json::object());world.request("load",{{"project",manifest.at("id")},{"scene",level}});f.mode=STRATUM_LIT;auto gallery=submit();check(gallery.draws==53&&gallery.layers==6,"level load reflected in same provider");
    world.request("unload",Json::object());check(submit().draws>0&&queries>10,"world lifetime and fallback");
    bool denied=false;try{provider.request("get",Json::object());}catch(const std::logic_error&){denied=true;}check(denied,"provider does not own a second World");
    std::cout<<"PASS shared World provider: blank, create, transform, undo, material, wire/unlit, grid, delete, load and unload\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
