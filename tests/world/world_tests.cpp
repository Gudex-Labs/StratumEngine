#include "world.hpp"

#include <cmath>
#include <algorithm>
#include <array>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace {
using namespace stratum::world;
constexpr auto project="1ee5caf0-35c0-4484-8133-ba4329b532c4";
constexpr auto level="2ee5caf0-35c0-4484-8133-ba4329b532c4";

void expect(bool value,const char* message) {
    if(!value) throw std::runtime_error(message);
}
template<class F> void reject(F&& fn) {
    bool failed=false;
    try {fn();} catch(const std::exception&) {failed=true;}
    expect(failed,"Expected operation to be rejected");
}
void create_level(World& w) {
    const auto made=w.request("new",{{"project",project},{"id",level},{"name","Box Room"}});
    expect(made.at("entities").empty()&&made.at("dirty")==true,"Blank new level");
}
uint64_t entity(World& w, const char* name,uint64_t parent=0) {
    return w.request("create",{{"name",name},{"parent",parent}}).at("affected").get<uint64_t>();
}

void hierarchy() {
    World w;
    create_level(w);
    const auto a=entity(w,"Parent"),b=entity(w,"Child",a),c=entity(w,"Grandchild",b);
    expect(a!=b&&b!=c,"IDs must be unique");
    const auto before=w.request("export",Json::object());
    reject([&]{w.request("parent",{{"id",a},{"parent",c}});});
    expect(w.request("export",Json::object())==before,"Failed parent operation is atomic");
    w.request("destroy",{{"id",b}});
    expect(w.request("get",Json::object()).at("entities").size()==1,"Destroy removed subtree");
    reject([&]{w.request("rename",{{"id",c},{"name","Deleted"}});});
    const auto replacement=entity(w,"Replacement",a);
    expect(replacement!=b&&replacement!=c,"IDs must not be reused");
    w.request("unload",Json::object());
    expect(w.request("get",Json::object()).is_null(),"Unload closes world");
    create_level(w);
    expect(entity(w,"Other")!=a,"Generation differs across opens");
    reject([&]{w.request("active",{{"id",a},{"active",false}});});
}

void components_test() {
    World w;
    create_level(w);
    const auto id=entity(w,"Primitive");
    expect(w.request("metadata",Json::object()).size()==4,"Registered metadata");
    w.request("component",{{"id",id},{"key","mesh"},{"action","add"}});
    reject([&]{w.request("component",{{"id",id},{"key","mesh"},{"action","add"}});});
    reject([&]{w.request("component",{{"id",id},{"key","physics"},{"action","add"}});});
    w.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"primitive","sphere"}}}});
    auto draw=[](void* p,const StratumWorldDraw* item) noexcept -> StratumResult {
        *static_cast<StratumWorldDraw*>(p)=*item; return STRATUM_OK;
    };
    StratumWorldDraw value{};
    expect(w.visit(draw,&value)==STRATUM_OK&&value.entity==id&&value.primitive==STRATUM_WORLD_SPHERE,"Mesh visitor");
    uint32_t preview=99;expect(w.preview_material(id,&preview)==STRATUM_OK&&preview==STRATUM_PREVIEW_NONE,"Default preview material");
    w.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"previewMaterial","brick"}}}});
    expect(w.preview_material(id,&preview)==STRATUM_OK&&preview==STRATUM_PREVIEW_BRICK,"Explicit preview material");
    reject([&]{w.request("component",{{"id",id},{"key","mesh"},{"action","update"},{"values",{{"previewMaterial","unknown"}}}});});
    expect(w.preview_material(id,&preview)==STRATUM_OK&&preview==STRATUM_PREVIEW_BRICK,"Invalid material leaves state unchanged");
    w.request("component",{{"id",id},{"key","visibility"},{"action","add"}});
    w.request("component",{{"id",id},{"key","visibility"},{"action","update"},{"values",{{"visible",false}}}});
    value={};
    expect(w.visit(draw,&value)==STRATUM_OK&&!value.entity,"Hidden mesh must not draw");
    w.request("component",{{"id",id},{"key","mesh"},{"action","remove"}});
    expect(!w.request("get",Json::object()).at("entities").at(0).at("components").contains("mesh"),"Component removal");
}

void material_hover_test() {
    World w;create_level(w);
    const auto cube=w.request("create",{{"name","Cube"},{"primitive","cube"}}).at("affected").get<uint64_t>();
    const auto sphere=w.request("create",{{"name","Sphere"},{"primitive","sphere"}}).at("affected").get<uint64_t>();
    const auto empty=entity(w,"Empty");
    const auto before=w.request("get",Json::object());
    const auto exported=w.request("export",Json::object());
    const auto hover=[&](uint64_t id){return w.request("materialPreview",{{"id",id},{"preset","brick"},{"tint",{.1f,.2f,.3f,1.f}}});};
    const auto tint=[&](uint64_t id){
        struct Probe{uint64_t id;std::array<float,4> tint{};} probe{id};
        const auto draw=[](void* p,const StratumWorldDraw* item) noexcept -> StratumResult{
            auto& v=*static_cast<Probe*>(p);if(item->entity==v.id)std::copy_n(item->tint,4,v.tint.begin());return STRATUM_OK;};
        expect(w.visit(draw,&probe)==STRATUM_OK,"Render visit");return probe.tint;};
    const auto preset=[&](uint64_t id){uint32_t v{};expect(w.preview_material(id,&v)==STRATUM_OK,"Render material");return v;};
    const auto original=tint(cube),other=tint(sphere),temporary=std::array<float,4>{.1f,.2f,.3f,1.f};
    expect(hover(cube)==Json({{"accepted",true},{"changed",true}}),"First hover accepted");
    expect(hover(cube)==Json({{"accepted",true},{"changed",false}}),"Same target does not invalidate again");
    expect(tint(cube)==temporary&&preset(cube)==STRATUM_PREVIEW_BRICK&&tint(sphere)==other&&preset(sphere)==STRATUM_PREVIEW_NONE,"Override only hovered mesh");
    expect(w.request("get",Json::object())==before&&w.request("export",Json::object())==exported,"Preview cannot change revision, dirty state or serialized scene");
    expect(hover(sphere).at("accepted")==true&&tint(cube)==original&&tint(sphere)==temporary,"Hover moves between meshes");
    expect(hover(empty).at("accepted")==false&&tint(sphere)==other,"Non-mesh clears preview");
    expect(hover(cube).at("accepted")==true,"Re-enter mesh");
    reject([&]{w.request("materialPreview",{{"id",cube},{"preset","brick"},{"tint",{2,0,0,1}}});});
    expect(w.request("materialPreview",Json::object()).at("changed")==true&&tint(cube)==original,"Leave or cancel restores render parameters");
    expect(w.request("materialPreview",Json::object()).at("changed")==false,"Repeated clear idempotent");
    expect(w.request("get",Json::object())==before,"No editor state change after drag cancellation");
    w.request("batch",{{"edits",Json::array({{{"command","component"},{"args",{{"id",cube},{"key","mesh"},{"action","update"},{"values",{{"previewMaterial","brick"},{"tint",temporary}}}}}}})}});
    expect(tint(cube)==temporary,"Drop commits normally");
    w.request("undo",Json::object());expect(tint(cube)==original,"One undo restores committed material");
    w.request("redo",Json::object());expect(tint(cube)==temporary,"Redo restores committed material");
    hover(sphere);w.request("load",{{"project",project},{"scene",exported.at("scene")}});
    const auto state=w.request("get",Json::object());const auto newSphere=state.at("entities").at(1).at("id").get<uint64_t>();
    expect(tint(newSphere)==other&&preset(newSphere)==STRATUM_PREVIEW_NONE,"Load discards transient preview and old handles");
    expect(hover(sphere).at("accepted")==false,"Stale world handle rejected");
}

void persistence() {
    World w;
    create_level(w);
    const auto a=entity(w,"Parent"),b=entity(w,"Child",a);
    w.request("duplicate",{{"id",b},{"name","Copy"}});
    const auto exported=w.request("export",Json::object());
    const auto& scene=exported.at("scene");
    w.request("saved",{{"revision",exported.at("revision")}});
    expect(w.request("get",Json::object()).at("dirty")==false,"Mark saved");
    const auto loaded=w.request("load",{{"project",project},{"scene",scene}});
    expect(loaded.at("entities").size()==3&&loaded.at("dirty")==false,"Reload snapshot");
    expect(w.request("export",Json::object()).at("scene")==scene,"Stable payload through reload");
    reject([&]{w.request("destroy",{{"id",b}});});
    auto bad=scene;bad["version"]=2;
    reject([&]{w.request("load",{{"project",project},{"scene",bad}});});
    bad=scene;bad["entities"][0]["parent"]=2;
    reject([&]{w.request("load",{{"project",project},{"scene",bad}});});
    reject([&]{w.request("load",{{"project","9ee5caf0-35c0-4484-8133-ba4329b532c4"},{"scene",scene}});});
    expect(w.request("export",Json::object()).at("scene")==scene,"Failed load leaves current level intact");
    World independent;
    create_level(independent);
    expect(independent.request("get",Json::object()).at("entities").empty(),"Separate world instance");
}

void transforms() {
    World w;
    create_level(w);
    const auto a=entity(w,"A"),b=entity(w,"B",a);
    w.request("transform",{{"id",a},{"position",{10,3,5}},{"scale",{-2,3,4}}});
    const auto changed=w.request("transform",{{"id",b},{"position",{6,2,1}}});
    const auto model=changed.at("entities").at(1).at("model");
    expect(model.at(12)==-2&&model.at(13)==9&&model.at(14)==9,"Hierarchy with signed nonuniform scale");
    const auto root=w.request("parent",{{"id",b},{"parent",0},{"keepWorld",true}});
    const auto matrix=root.at("entities").at(1).at("model");
    for(size_t i=0;i<16;++i)
        expect(std::abs(model.at(i).get<float>()-matrix.at(i).get<float>())<1e-4f,"Preserve world matrix");
    reject([&]{w.request("transform",{{"id",b},{"scale",{0,1,1}}});});
    reject([&]{w.request("transform",{{"id",b},{"position",{1e100,0,0}}});});
    auto parent=b;
    for(int i=0;i<300;++i) parent=entity(w,"Nested",parent);
    expect(w.request("get",Json::object()).at("entities").size()==302,"Deep hierarchy");
}
}

void editing() {
    World w;
    create_level(w);
    const auto state=w.request("create",{{"name","Pick me"},{"primitive","cube"}});
    const auto id=state.at("affected").get<uint64_t>();
    const Json view={{"width",640},{"height",360},{"ortho",false},{"camera",{{"eye",{-420,-540,305}},
        {"target",{0,0,0}},{"orthoHalfHeight",305}}},{"viewport",{{"up",{0,0,1}},{"fov",51}}}};
    expect(w.request("pick",{{"view",view},{"pixel",{320,180}}})==id,"Perspective picking");
    expect(w.request("pick",{{"view",view},{"pixel",{1,1}}})==0,"Off-object picking");
    auto large=view;large["width"]=3840;large["height"]=2160;
    expect(w.request("pick",{{"view",large},{"pixel",{1920,1080}}})==id,"UHD picking beyond legacy readback limits");
    expect(w.request("rectangleSelect",{{"view",large},{"box",{1900,1060,1940,1100}}})==Json::array({id}),"UHD marquee");
    expect(!w.request("gizmo",{{"id",id},{"tool","translate"},{"space","world"},{"view",large}}).at("axes").empty(),"UHD gizmo");
    auto invalid=large;invalid["width"]=4097;
    reject([&]{w.request("pick",{{"view",invalid},{"pixel",{1920,1080}}});});
    auto top=view;top["ortho"]=true;top["camera"]["eye"]={0,0,700};top["viewport"]["up"]={1,0,0};
    expect(w.request("pick",{{"view",top},{"pixel",{320,180}}})==id,"Top ortho picking");
    w.request("saved",{{"revision",state.at("revision")}});
    const auto args=Json{{"id",id},{"axis",0},{"tool","translate"},{"space","world"},{"view",view},{"start",{320,180}},{"snap",10}};
    const auto gizmo=w.request("gizmo",args);
    const auto& axis=gizmo.at("axes").at(0);
    const auto dx=axis.at("to").at(0).get<float>()-axis.at("from").at(0).get<float>();
    const auto dy=axis.at("to").at(1).get<float>()-axis.at("from").at(1).get<float>();
    // Display LOD does not dictate translation snap; cumulative updates
    // continue to use the original operation state.
    w.request("grid",{{"step",2500}});
    w.request("gizmoBegin",args);
    w.request("gizmoUpdate",{{"delta",{0,0}}});
    expect(w.request("get",Json::object()).at("entities").at(0).at("model").at(12)==0,"No snap at drag start");
    w.request("gizmoUpdate",{{"delta",{dx,dy}}});
    w.request("gizmoUpdate",{{"delta",{dx*2,dy*2}}});
    const auto committed=w.request("gizmoCommit",Json::object());
    const auto x=committed.at("entities").at(0).at("model").at(12).get<float>();
    expect(x>0&&std::abs(x/10-std::round(x/10))<1e-5f,"Snapped translation");
    const auto undo=w.request("undo",Json::object());
    expect(undo.at("entities").at(0).at("model").at(12)==0&&undo.at("dirty")==false,"One undo for complete drag");
    expect(w.request("redo",Json::object()).at("entities").at(0).at("model").at(12)==x,"Redo transform");
    const auto current=w.request("get",Json::object());
    w.request("gizmoBegin",args);
    w.request("gizmoUpdate",{{"delta",{dx,dy}}});
    const auto cancelled=w.request("gizmoCancel",Json::object());
    expect(cancelled==current,"Cancel returns edit state before drag");
    // Actual off-grid origin: zero delta must not align the object to world zero.
    w.request("transform",{{"id",id},{"position",{3,0,0}}});
    const auto offGrid=w.request("get",Json::object());
    w.request("gizmoBegin",args);
    w.request("gizmoUpdate",{{"delta",{0,0}}});
    expect(w.request("get",Json::object()).at("entities").at(0).at("model").at(12)==3,"Off-grid origin is retained at drag start");
    w.request("gizmoUpdate",{{"delta",{dx*2,dy*2}}});
    const float offX=w.request("get",Json::object()).at("entities").at(0).at("model").at(12).get<float>();
    expect(offX>3&&std::abs((offX-3)/10-std::round((offX-3)/10))<1e-5f,"Relative snap preserves off-grid origin");
    expect(w.request("gizmoCancel",Json::object())==offGrid,"Off-grid cancellation restores original state");
    w.request("transform",{{"id",id},{"position",{x,0,0}}});


    w.request("transform",{{"id",id},{"euler",{0,0,31}},{"scale",{1,2,3}}});
    Json scaleArgs={{"id",id},{"tool","scale"},{"space","world"},{"axis",0},{"view",view},{"snap",0}};
    const auto scaleAxes=w.request("gizmo",scaleArgs).at("axes");
    auto scaleLocal=scaleArgs;scaleLocal["space"]="local";
    expect(scaleAxes==w.request("gizmo",scaleLocal).at("axes"),"Scale uses local axes even when requested in world space");
    const auto scaledAxis=std::ranges::find_if(scaleAxes,[](const auto& axis){return axis.at("axis")==0;});
    expect(scaledAxis!=scaleAxes.end(),"Rotated local scale axis visible");
    const auto to=scaledAxis->at("to").get<std::array<float,2>>();
    scaleArgs["start"]=to;w.request("gizmoBegin",scaleArgs);
    // A half-screen segment is not half the world-space axis under perspective.
    // Project a point at exactly 1.5 handle lengths from the initial pivot.
    using namespace stratum::math;
    const Vec3 eye{-420,-540,305},pivot{x,0,0};
    const auto camera=TryLookAtRH(eye,{},Up);
    const auto projection=TryPerspectiveRH_NO(DegreesToRadians(51.f),640.f/360.f,5,8500);
    const auto outward=*TryNormalize(eye);
    const float units=2.f*Dot(eye-pivot,outward)*std::tan(DegreesToRadians(51.f)*.5f)/360.f*66.f;
    const auto direction=RotateUnit(*TryAxisAngle(Up,DegreesToRadians(31.f)),Forward);
    const auto target=TryProject(pivot+1.5f*units*direction,*projection * *camera,{0,0,640,360});
    expect(target.has_value(),"Perspective scale target projects");
    expect(w.request("gizmoUpdate",{{"delta",{target->pixelDepth.x-to[0],target->pixelDepth.y-to[1]}}})==true,"Perspective scale update");
    const auto scaled=w.request("gizmoCommit",Json::object()).at("entities").at(0);
    expect(std::abs(scaled.at("transform").at("scale").at(0).get<float>()-1.5f)<.001f,"Rotated object scales without shear");
    expect(scaled.at("transform").at("scale").at(1)==2&&scaled.at("transform").at("scale").at(2)==3,"Scale preserves untouched axes");
    w.request("transform",{{"id",id},{"axisEdit",{{"field","position"},{"index",0},{"value",123}}}});
    const auto axes=w.request("transform",{{"id",id},{"axisEdit",{{"field","position"},{"index",1},{"value",456}}}}).at("entities").at(0).at("transform").at("position");
    expect(axes.at(0)==123&&axes.at(1)==456,"Sequential inspector edits preserve previous axes");
    reject([&]{w.request("transform",{{"id",id},{"axisEdit",{{"field","position"},{"index",3},{"value",0}}}});});

    World csg;
    create_level(csg);
    Json component={{"primitive","box"},{"size",{100,100,100}},{"operation","add"},{"segments",12}};
    const auto add=csg.request("create",{{"name","Solid"},{"components",{{"brush",component}}}});
    const auto brush=add.at("affected");
    expect(csg.request("pick",{{"view",view},{"pixel",{320,180}}})==brush,"Pick a visible Brush surface");
    expect(!csg.request("selectionOutline",{{"id",brush},{"view",view}}).empty(),"Project Brush outline");
    expect(csg.request("rectangleSelect",{{"view",view},{"box",{300,160,340,200}}})==Json::array({brush}),"Marquee projects visible entity centers");
    component["operation"]="subtract";component["order"]=1;
    csg.request("create",{{"name","Cut"},{"components",{{"brush",component}}}});
    expect(csg.request("pick",{{"view",view},{"pixel",{320,180}}})==0,"Identical subtraction removes the pick surface");
}
void selection_test(){
    World w;create_level(w);
    const Json view={{"width",640},{"height",360},{"ortho",true},{"camera",{{"eye",{0,0,700}},{"target",{0,0,0}},{"orthoHalfHeight",180}}},{"viewport",{{"up",{0,1,0}},{"fov",51}}}};
    const auto create=[&](const char* kind,const char* name){return w.request("create",{{"name",name},{"primitive",kind}}).at("affected");};
    const auto pick=[&](float x,float y){return w.request("pick",{{"view",view},{"pixel",{x,y}}});};
    const auto outline=[&](const Json& id){return w.request("selectionOutline",{{"id",id},{"view",view}});};
    const auto rect=[&](const char* mode,const Json& box){return w.request("rectangleSelect",{{"mode",mode},{"view",view},{"box",box}});};
    const auto sphere=create("sphere","Sphere");
    expect(pick(320,180)==sphere&&pick(369,229)==0,"Exact sphere triangles, no bounding-box corner pick");
    const auto round=outline(sphere);expect(round.size()>=30&&round.size()<=80,"Sphere silhouette, not bounding box or triangle wireframe");
    for(const auto& edge:round)for(const auto& p:edge)expect(std::abs(std::hypot(p.at(0).get<double>()-320,p.at(1).get<double>()-180)-50)<.8,"Sphere contour follows tessellated surface");
    expect(rect("contain",{260,120,380,240})==Json::array({sphere}),"Marquee contains actual surface");
    expect(rect("contain",{315,175,325,185}).empty(),"Contain does not select larger object");
    expect(rect("touch",{365,175,375,185})==Json::array({sphere}),"Crossing selects geometry without pivot");
    expect(rect("touch",{367,227,375,235}).empty(),"Crossing rejects empty sphere bounding-box corner");
    const auto cover=create("cube","Occluder");
    w.request("transform",{{"id",cover},{"position",{0,0,180}},{"scale",{2,2,1}}});
    expect(pick(320,180)==cover,"Closest opaque surface wins");
    expect(outline(sphere).empty(),"Fully occluded sphere has no x-ray contour");
    expect(outline(cover).size()==4,"Cube contour excludes internal diagonal");
    w.request("transform",{{"id",cover},{"position",{50,0,180}},{"scale",{1,2,1}}});
    const auto partial=outline(sphere);expect(!partial.empty()&&partial.size()<round.size(),"Partial occlusion clips contour");
    for(const auto& edge:partial)for(const auto& p:edge)expect(p.at(0).get<double>()<=320.001,"No hidden contour on covered half");
    const auto group=w.request("selectionOutlines",{{"view",view},{"ids",{sphere,cover,sphere,0}}});
    expect(!group.at("limited").get<bool>()&&group.at("outlines").size()==2,"All selected visible contours, deduplicated stale IDs ignored");
    w.request("component",{{"id",cover},{"key","visibility"},{"action","add"}});
    w.request("component",{{"id",cover},{"key","visibility"},{"action","update"},{"values",{{"visible",false}}}});
    expect(pick(320,180)==sphere&&outline(sphere)==round&&outline(cover).empty(),"Hidden object neither picks nor occludes");
    w.request("transform",{{"id",sphere},{"scale",{-2,1,1}}});
    expect(pick(320,180)==sphere&&!outline(sphere).empty(),"Mirrored nonuniform scale remains pickable and outlined");
    w.request("active",{{"id",sphere},{"active",false}});expect(pick(320,180)==0&&outline(sphere).empty(),"Inactive object excluded");
    const auto plane=create("plane","Plane");
    expect(pick(320,180)==plane,"Exact rendered plane location");
    auto fromBelow=view;fromBelow["camera"]["eye"]={0,0,-700};
    expect(w.request("pick",{{"view",fromBelow},{"pixel",{320,180}}})==0,"Back face not pickable by common exterior policy");
    // A CSG subtraction erases a surface; source brush edit mode remains separate.
    World csg;create_level(csg);Json component={{"primitive","box"},{"size",{100,100,100}},{"operation","add"},{"segments",12}};
    const auto solid=csg.request("create",{{"name","Solid"},{"components",{{"brush",component}}}}).at("affected");
    expect(!csg.request("selectionOutline",{{"id",solid},{"view",view}}).empty(),"Actual CSG contour");
    component["operation"]="subtract";component["order"]=1;
    csg.request("create",{{"name","Cut"},{"components",{{"brush",component}}}});
    expect(csg.request("selectionOutline",{{"id",solid},{"view",view}}).empty(),"Erased CSG has no phantom outline");
    expect(csg.request("rectangleSelect",{{"view",view},{"mode","touch"},{"box",{0,0,640,360}}}).empty(),"Erased CSG has no phantom marquee selection");
    const auto before=w.request("get",Json::object());outline(plane);pick(320,180);rect("touch",{10,10,20,20});
    expect(w.request("get",Json::object())==before,"Selection queries do not mutate level or Undo history");
    std::cout<<"PASS mesh triangle picking, silhouette, full/partial occlusion, marquee, multi-selection, hidden/mirrored/CSG and read-only queries\n";
}
void focus_bounds() {
    World w;create_level(w);
    const auto parent=entity(w,"Parent");
    const auto cube=w.request("create",{{"name","Child cube"},{"primitive","cube"},{"parent",parent}}).at("affected");
    w.request("transform",{{"id",parent},{"position",{100,0,0}}});
    w.request("transform",{{"id",cube},{"position",{200,0,0}},{"scale",{2,1,1}},{"euler",{0,0,90}}});
    const auto before=w.request("get",Json::object());
    const auto a=w.request("focusBounds",{{"ids",{parent,cube}}});
    const auto near=[](const Json& v,size_t i,float n){return std::abs(v.at(i).get<float>()-n)<.02f;};
    expect(near(a.at("min"),0,100)&&near(a.at("max"),0,350)&&near(a.at("min"),1,-100)&&near(a.at("max"),1,100),"Parent pivot plus rotated and scaled child bounds");
    expect(w.request("get",Json::object())==before,"Focus must not dirty or revise the world");
    const auto sphere=w.request("create",{{"name","Ball"},{"primitive","sphere"}}).at("affected");
    w.request("transform",{{"id",sphere},{"position",{-100,0,0}},{"scale",{3,2,1}}});
    const auto both=w.request("focusBounds",{{"ids",{cube,sphere}}});
    expect(near(both.at("min"),0,-250)&&near(both.at("max"),0,350),"Multiple selection union");
    const auto brush=w.request("create",{{"name","Brush"},{"components",{{"brush",{{"primitive","box"},{"size",{200,400,600}},{"operation","add"},{"segments",12}}}}}}).at("affected");
    const auto b=w.request("focusBounds",{{"ids",{brush}}});
    expect(near(b.at("max"),2,300)&&near(b.at("min"),1,-200),"Real Brush source bounds");
    expect(w.request("focusBounds",{{"ids",Json::array()}}).is_null(),"Empty selection");
    w.request("destroy",{{"id",sphere}});
    reject([&]{w.request("focusBounds",{{"ids",{sphere}}});});
}
void preview_gallery(const char* filename){
    std::ifstream file(std::filesystem::u8path(filename));Json scene;file>>scene;
    World w;const auto state=w.request("load",{{"project",project},{"scene",scene}});
    expect(state.at("entities").size()==53,"Gallery entity count");
    std::array<unsigned,STRATUM_PREVIEW_COUNT> count{};
    for(const auto& e:state.at("entities")){
        uint32_t material{};expect(w.preview_material(e.at("id").get<uint64_t>(),&material)==STRATUM_OK&&material>0&&material<STRATUM_PREVIEW_COUNT,"Gallery material is valid");
        ++count[material];
    }
    for(size_t i=1;i<count.size();++i)expect(count[i]>0,"Every preview material is represented");
    const auto exported=w.request("export",Json::object()).at("scene");
    // The first load normalizes float32 properties; compare canonical data after a second load.
    World reopened;reopened.request("load",{{"project",project},{"scene",exported}});
    expect(reopened.request("export",Json::object()).at("scene")==exported,"Gallery canonical level round trip");
    for(size_t i=0;i<scene.at("entities").size();++i){const auto& before=scene.at("entities").at(i);const auto& after=exported.at("entities").at(i);
        expect(before.at("id")==after.at("id")&&before.at("components").at("mesh").at("previewMaterial")==after.at("components").at("mesh").at("previewMaterial"),"Gallery ID/material preserved");
        for(const auto* field:{"position","scale","rotation"})for(size_t k=0;k<before.at("transform").at(field).size();++k)
            expect(std::abs(before.at("transform").at(field).at(k).get<double>()-after.at("transform").at(field).at(k).get<double>())<1e-4,"Gallery transform preserved");
    }
}
void translate_test(){
    using namespace stratum::math;
    World w;create_level(w);
    const auto id=w.request("create",{{"name","Translate"},{"primitive","cube"}}).at("affected").get<uint64_t>();
    const auto get=[&](){return w.request("get",Json::object());};
    const auto model=[&](){const auto state=get();for(const auto& e:state.at("entities"))if(e.at("id")==id)return e;throw std::runtime_error("Entity missing");};
    const auto pos=[&](){const auto m=model().at("model");return Vec3{m[12].get<float>(),m[13].get<float>(),m[14].get<float>()};};
    const auto close=[](Vec3 a,Vec3 b){return Length(a-b)<.05f;};
    const Json perspective={{"width",960},{"height",600},{"ortho",false},{"camera",{{"eye",{-600,-800,650}},{"target",{0,0,0}},{"orthoHalfHeight",400}}},{"viewport",{{"up",{0,0,1}},{"fov",51}}}};
    const auto projectPixel=[](const Json& view,Vec3 p){
        const auto vec=[](const Json& j){return Vec3{j[0].get<float>(),j[1].get<float>(),j[2].get<float>()};};
        const auto& c=view.at("camera");const auto& v=view.at("viewport");
        const float width=view.at("width").get<float>(),height=view.at("height").get<float>(),half=c.at("orthoHalfHeight").get<float>();
        const auto m=TryLookAtRH(vec(c.at("eye")),vec(c.at("target")),vec(v.at("up")));
        const auto pr=view.at("ortho").get<bool>()?TryOrthographicRH_NO(-half*width/height,half*width/height,-half,half,5,7000):TryPerspectiveRH_NO(DegreesToRadians(v.at("fov").get<float>()),width/height,5,8500);
        const auto q=TryProject(p,*pr * *m,{0,0,width,height});expect(q.has_value(),"Projection exists");return Vec2{q->pixelDepth.x,q->pixelDepth.y};
    };
    const auto begin=[&](const Json& view,int axis,Vec3 start,std::string space="world",float snap=0,float scale=1){const auto p=projectPixel(view,start);w.request("gizmoBegin",{{"id",id},{"tool","translate"},{"axis",axis},{"space",space},{"view",view},{"start",{p.x,p.y}},{"snap",snap},{"displayScale",scale}});return p;};
    const auto move=[&](const Json& view,Vec2 start,Vec3 target){const auto d=projectPixel(view,target)-start;expect(w.request("gizmoUpdate",{{"delta",{d.x,d.y}}})==true,"Valid projected gesture");};
    const auto query=[&](const Json& view,float scale){return w.request("gizmo",{{"id",id},{"tool","translate"},{"space","world"},{"view",view},{"displayScale",scale}});};
    const auto baseline=get();const auto geometry=query(perspective,1);expect(geometry.at("axes").size()==3&&geometry.at("planes").size()==3,"Perspective six visible handles");
    // Perspective: projection is nonlinear. Cursor starts at actual world point on the handle.
    for(int i=0;i<3;++i){Vec3 axis{};axis[i]=1;const auto p=begin(perspective,i,axis*70.f);move(perspective,p,axis*270.f);expect(close(pos(),axis*200.f),"Perspective axis exact world displacement");move(perspective,p,axis*70.f);expect(close(pos(),{}),"Return to drag origin");expect(w.request("gizmoCommit",Json::object())==baseline,"Zero net displacement adds no history");}
    constexpr std::array<Vec3,3> starts{{{35,35,0},{35,0,35},{0,35,35}}},deltas{{{127,-66,0},{127,0,-66},{0,127,-66}}};
    for(int i=0;i<3;++i){auto start=begin(perspective,i+3,starts[i]);move(perspective,start,starts[i]+deltas[i]);expect(close(pos(),deltas[i]),"Plane exact displacement");expect(w.request("gizmoCancel",Json::object())==baseline,"Plane cancel restores exact state");}
    const auto top=[&](){auto v=perspective;v["ortho"]=true;v["camera"]["eye"]={0,0,800};v["viewport"]["up"]={1,0,0};return v;}();
    const auto tg=query(top,1);expect(tg.at("axes").size()==2&&tg.at("planes").size()==1&&tg.at("planes")[0].at("axis")==3,"Top view hides edge-on handles");
    auto half=top;half["width"]=480;half["height"]=300;const auto hg=query(half,.5f);
    for(size_t i=0;i<tg.at("axes").size();++i){const auto a=tg.at("axes")[i].at("to").get<std::array<float,2>>(),b=hg.at("axes")[i].at("to").get<std::array<float,2>>();expect(std::hypot(a[0]-2*b[0],a[1]-2*b[1])<.01f,"Render scale stable displayed gizmo");}
    w.request("transform",{{"id",id},{"position",{3,7,0}}});const auto offset=get();auto start=begin(top,3,{38,42,0},"world",50);move(top,start,{99,-39,0});expect(close(pos(),{53,-93,0}),"Relative two-axis snap preserves off-grid origin");auto committed=w.request("gizmoCommit",Json::object());expect(committed!=offset,"Plane committed");expect(close(pos(),{53,-93,0}),"Committed plane");w.request("undo",Json::object());expect(close(pos(),{3,7,0}),"One undo for plane drag");w.request("redo",Json::object());expect(close(pos(),{53,-93,0}),"Plane redo");
    // Local translation under a rotated and nonuniformly scaled hierarchy is
    // a position-only edit, not an affine decomposition of a sheared matrix.
    const auto parent=entity(w,"Parent");w.request("transform",{{"id",parent},{"euler",{0,0,31}},{"scale",{2,3,4}}});
    w.request("parent",{{"id",id},{"parent",parent},{"keepWorld",false}});w.request("transform",{{"id",id},{"position",{0,0,0}},{"euler",{0,0,27}},{"scale",{-1,2,3}}});
    auto before=model();auto m=before.at("model");const auto axis=*TryNormalize(Vec3{m[0].get<float>(),m[1].get<float>(),m[2].get<float>()});
    start=begin(top,0,axis*35.f,"local");move(top,start,axis*115.f);expect(close(pos(),axis*80.f),"Local mirrored child translation");auto after=model();expect(after.at("transform").at("rotation")==before.at("transform").at("rotation")&&after.at("transform").at("scale")==before.at("transform").at("scale"),"Translation preserves rotation and signed scale exactly");w.request("gizmoCancel",Json::object());
    reject([&]{begin(top,2,{0,0,0});});
    std::cout<<"PASS translate ray planes, perspective, relative snap, hierarchy, render scale, undo and cancel\n";
}
void rotation_test(){
    using namespace stratum::math;
    World w;create_level(w);
    const auto id=w.request("create",{{"name","Rotate"},{"primitive","cube"}}).at("affected").get<uint64_t>();
    const auto get=[&](){return w.request("get",Json::object());};
    const auto current=[&](){const auto state=get();for(const auto& e:state.at("entities"))if(e.at("id")==id)return e.at("transform");throw std::runtime_error("Entity missing");};
    const auto quaternion=[](const Json& t){const auto q=t.at("rotation");return Quaternion{q[0].get<float>(),q[1].get<float>(),q[2].get<float>(),q[3].get<float>()};};
    const auto equals=[](Quaternion a,Quaternion b){return std::abs(Dot(a,b))>.999999f;};
    const Json perspective={{"width",960},{"height",600},{"ortho",false},{"camera",{{"eye",{-600,-800,650}},{"target",{0,0,0}},{"orthoHalfHeight",400}}},{"viewport",{{"up",{0,0,1}},{"fov",51}}}};
    auto top=perspective;top["ortho"]=true;top["camera"]["eye"]={0,0,800};top["viewport"]["up"]={1,0,0};
    const auto geometry=[&](const Json& view,std::string space="world",float scale=1.f){return w.request("gizmo",{{"id",id},{"tool","rotate"},{"space",space},{"view",view},{"displayScale",scale}});};
    const auto ring=[&](const Json& view,int axis,std::string space="world",float scale=1.f){const auto g=geometry(view,space,scale);for(const auto& a:g.at("axes"))if(a.at("axis")==axis)return a.at("ring");throw std::runtime_error("Missing visible ring");};
    const auto begin=[&](const Json& view,int axis,const Json& points,std::string space="world",float snap=0){const auto start=points[0];w.request("gizmoBegin",{{"id",id},{"tool","rotate"},{"axis",axis},{"space",space},{"view",view},{"start",start},{"snap",snap}});return start.get<std::array<float,2>>();};
    const auto move=[&](const Json& points,const std::array<float,2>& start,int i){const auto p=points[i].get<std::array<float,2>>();return w.request("gizmoUpdate",{{"delta",{p[0]-start[0],p[1]-start[1]}}});};
    const auto angle=[&](){return w.request("gizmoAngle",Json::object()).get<float>();};
    const auto cancel=[&](){return w.request("gizmoCancel",Json::object());};
    const auto commit=[&](){return w.request("gizmoCommit",Json::object());};
    const auto baseline=get();expect(geometry(perspective).at("axes").size()==3,"Perspective XYZ rings visible");
    for(int i=0;i<3;++i){auto pts=ring(perspective,i);expect(pts.size()==97,"Closed 96 segment ring");auto start=begin(perspective,i,pts);Vec3 axis{};axis[i]=1;
        expect(move(pts,start,24)==true&&std::abs(angle()-90)<.02f,"Exact perspective quarter turn");
        expect(equals(quaternion(current()),*TryAxisAngle(axis,DegreesToRadians(90.f))),"Correct signed world rotation");
        expect(move(pts,start,48)==true&&move(pts,start,72)==true&&move(pts,start,96)==true&&std::abs(angle()-360)<.03f,"Unwrap at 180 and 360");
        expect(commit()==baseline,"Full turn does not create undo history");}
    expect(geometry(top).at("axes").size()==1&&geometry(top).at("axes")[0].at("axis")==2,"Top view only accessible Z ring");
    for(int i=0;i<3;++i)for(float side:{-1.f,1.f}){
        auto axial=top;Vec3 axis{};axis[i]=1;const auto camera=axis*800.f*side;
        axial["camera"]["eye"]={camera.x,camera.y,camera.z};axial["viewport"]["up"]=i==2?Json::array({1,0,0}):Json::array({0,0,1});
        const auto g=geometry(axial);expect(g.at("axes").size()==1&&g.at("axes")[0].at("axis")==i,"Axial view hides edge-on rings");
        const auto points=ring(axial,i);auto from=begin(axial,i,points,"world",30.f);
        expect(move(points,from,11)==true&&std::abs(angle()-30)<.01f,"Axial signed angle with 30 degree snap");
        expect(equals(quaternion(current()),*TryAxisAngle(axis,DegreesToRadians(30.f))),"Axial direction correct from both sides");
        expect(cancel()==baseline,"Axial cancellation restores baseline");
    }
    auto half=top;half["width"]=480;half["height"]=300;auto full=ring(top,2),small=ring(half,2,"world",.5f);
    for(size_t i=0;i<full.size();++i){auto p=full[i].get<std::array<float,2>>(),q=small[i].get<std::array<float,2>>();expect(std::hypot(p[0]-2*q[0],p[1]-2*q[1])<.02f,"Ring stable across render scale");}
    auto start=begin(top,2,full,"world",15);expect(move(full,start,11)==true&&std::abs(angle()-45)<.01f,"Angle snap relative to gesture start");
    expect(move(full,start,24)==true&&move(full,start,48)==true&&move(full,start,72)==true&&move(full,start,96)==true&&move(full,start,24)==true&&std::abs(angle()-450)<.01f,"Multi-turn accumulated angle");
    auto transformed=current();commit();w.request("undo",Json::object());expect(quaternion(current())==Quaternion::Identity(),"Single undo restores rotation");w.request("redo",Json::object());expect(current()==transformed,"Redo restores exact quaternion");
    w.request("undo",Json::object());start=begin(top,2,full);expect(move(full,start,72)==true&&std::abs(angle()+90)<.02f,"Negative rotation direction");
    const auto center=geometry(top).at("axes")[0].at("from").get<std::array<float,2>>();expect(w.request("gizmoUpdate",{{"delta",{center[0]-start[0],center[1]-start[1]}}})==false,"Center singularity rejected");expect(std::abs(angle()+90)<.02f,"Invalid sample keeps last applied angle");cancel();
    reject([&]{w.request("gizmoBegin",{{"id",id},{"tool","rotate"},{"axis",0},{"space","world"},{"view",top},{"start",full[0]}});});
    const auto parent=entity(w,"Parent");w.request("transform",{{"id",parent},{"euler",{0,0,21}},{"scale",{2,3,4}}});
    w.request("parent",{{"id",id},{"parent",parent},{"keepWorld",false}});w.request("transform",{{"id",id},{"position",{4,-7,3}},{"euler",{0,0,27}},{"scale",{-1,2,3}}});
    const auto before=current(),snapshot=get();auto pts=ring(top,2,"local");start=begin(top,2,pts,"local");expect(move(pts,start,24)==true&&std::abs(angle()-90)<.02f,"Local affine ring exact quarter turn");
    auto after=current();expect(after.at("position")==before.at("position")&&after.at("scale")==before.at("scale"),"Position and signed scale preserved");expect(equals(quaternion(after),quaternion(before)* *TryAxisAngle(Up,DegreesToRadians(90.f))),"Local postmultiply correct");expect(cancel()==snapshot,"Cancel restores entire state");
    pts=ring(top,2);start=begin(top,2,pts);expect(move(pts,start,12)==false&&current()==before,"Unrepresentable world shear rejected without corrupting transform");expect(cancel()==snapshot,"Blocked rotation cancellation");
    w.request("transform",{{"id",parent},{"scale",{-2,2,2}}});const auto mirrored=current();pts=ring(top,2);start=begin(top,2,pts);expect(move(pts,start,24)==true,"Mirrored uniform parent world rotation");expect(current().at("scale")==mirrored.at("scale")&&current().at("position")==mirrored.at("position"),"Mirrored world rotation retains signed local TRS");cancel();
    std::cout<<"PASS rotation XYZ, signed angles, multi-turn, snap, render scale, local affine hierarchy, shear rejection, undo and cancel\n";
}
void scale_group_test(){
    using namespace stratum::math;
    World w;create_level(w);
    const auto a=entity(w,"Active"),b=entity(w,"Other"),child=entity(w,"Child",b);
    w.request("transform",{{"id",a},{"scale",{-1,2,3}}});
    w.request("transform",{{"id",b},{"position",{100,0,0}},{"scale",{1,1,1}}});
    w.request("transform",{{"id",child},{"position",{25,0,0}}});
    const auto get=[&](){return w.request("get",Json::object());};
    const auto obj=[&](uint64_t id){const auto state=get();for(auto e:state.at("entities"))if(e.at("id")==id)return e;throw std::runtime_error("Missing entity");};
    const auto tr=[&](uint64_t id){return obj(id).at("transform");};
    const auto pos=[&](uint64_t id){const auto m=obj(id).at("model");return Vec3{m[12].get<float>(),m[13].get<float>(),m[14].get<float>()};};
    const auto close=[](Vec3 a,Vec3 b){return Length(a-b)<.03f;};
    const auto scale=[&](uint64_t id){auto s=tr(id).at("scale").get<std::array<float,3>>();return Vec3{s[0],s[1],s[2]};};
    Json top={{"width",960},{"height",600},{"ortho",true},{"camera",{{"eye",{0,0,800}},{"target",{0,0,0}},{"orthoHalfHeight",400}}},{"viewport",{{"up",{1,0,0}},{"fov",51}}}};
    const auto geometry=[&](uint64_t id,const char* tool,const Json& view){return w.request("gizmo",{{"id",id},{"tool",tool},{"space","world"},{"view",view}});};
    const auto axis=[&](uint64_t id,const char* tool,int i,const Json& view){const auto g=geometry(id,tool,view);for(auto e:g.at("axes"))if(e.at("axis")==i)return e;throw std::runtime_error("Missing axis");};
    const auto begin=[&](uint64_t id,Json ids,const char* tool,int index,Json start,float snap=0.f,Json view=Json()){if(view.is_null())view=top;return w.request("gizmoBegin",{{"id",id},{"ids",ids},{"tool",tool},{"space","world"},{"axis",index},{"view",view},{"start",start},{"snap",snap}});};
    const auto move=[&](float x,float y){return w.request("gizmoUpdate",{{"delta",{x,y}}});};
    const auto cancel=[&](){return w.request("gizmoCancel",Json::object());};
    const auto commit=[&](){return w.request("gizmoCommit",Json::object());};
    const auto saved=w.request("export",Json::object());w.request("saved",{{"revision",saved.at("revision")}});
    const auto baseline=get(),childBefore=tr(child);auto center=geometry(a,"scale",top).at("uniform");
    expect(center.is_array(),"Visible central uniform scale handle");
    begin(a,{a},"scale",3,center,.25f);expect(move(30,0)==true,"Uniform scale update");expect(close(scale(a),{-1.5f,3,4.5f}),"Uniform relative snap retains signed scale and ratio");expect(w.request("gizmoFactor",Json::object())==1.5f,"Scale feedback");expect(cancel()==baseline,"Single scale cancel exact");
    auto gx=axis(a,"scale",0,top);auto start=gx.at("to").get<std::array<float,2>>(),from=gx.at("from").get<std::array<float,2>>();
    begin(a,{a},"scale",0,gx.at("to"),.25f);expect(move((start[0]-from[0])*.5f,(start[1]-from[1])*.5f)==true&&close(scale(a),{-1.5f,2,3}),"Scale only selected local axis");cancel();
    begin(a,{a,b,child,b},"scale",3,center,.25f);expect(move(33,0)==true,"Scale group uniform");expect(close(scale(a),{-1.5f,3,4.5f})&&close(scale(b),{1.5f,1.5f,1.5f})&&close(pos(b),{150,0,0})&&close(pos(child),{187.5f,0,0}),"Group pivot and descendants transformed once");expect(tr(child)==childBefore,"Descendant local TRS unchanged");
    expect(move(66,0)==true&&close(pos(b),{200,0,0}),"Cumulative scale evaluated from original");expect(move(33,0)==true&&close(pos(b),{150,0,0}),"Group scale no drift");
    const auto after=commit();expect(after.at("revision").get<uint64_t>()==baseline.at("revision").get<uint64_t>()+1&&after.at("dirty")==true,"One revision for entire gesture");
    const auto undo=w.request("undo",Json::object());expect(undo.at("entities")==baseline.at("entities")&&undo.at("dirty")==false,"Single undo restores whole group and clean state");expect(w.request("redo",Json::object()).at("entities")==after.at("entities"),"Redo restores whole group");w.request("undo",Json::object());
    auto base=get();auto ring=axis(a,"rotate",2,top).at("ring");auto r0=ring[0].get<std::array<float,2>>(),r1=ring[24].get<std::array<float,2>>();
    begin(a,{a,b,child},"rotate",2,ring[0],15);expect(move(r1[0]-r0[0],r1[1]-r0[1])==true,"Group world rotation");expect(close(pos(b),{0,100,0})&&close(pos(child),{0,125,0})&&close(scale(a),{-1,2,3})&&tr(child)==childBefore,"Group rotation around active pivot preserves signed scales");expect(cancel()==base,"Group rotation cancellation");
    gx=axis(a,"translate",0,top);start=gx.at("to").get<std::array<float,2>>();from=gx.at("from").get<std::array<float,2>>();
    begin(a,{a,b,child},"translate",0,gx.at("to"));expect(move(start[0]-from[0],start[1]-from[1])==true,"Group translation");const auto shift=pos(a);expect(close(pos(b),Vec3{100,0,0}+shift)&&close(pos(child),Vec3{125,0,0}+shift)&&tr(child)==childBefore,"Translation group moves root only");expect(cancel()==base,"Group translate cancellation");
    // Last-selected child is the pivot while its selected ancestor receives the operation.
    center=geometry(child,"scale",top).at("uniform");begin(child,{b,child},"scale",3,center);expect(move(66,0)==true&&close(pos(child),{125,0,0})&&close(pos(b),{75,0,0})&&tr(child)==childBefore,"Child pivot with selected parent, no double transform");expect(cancel()==base,"Ancestor/child cancel");
    // An aligned axis group scale is representable; a rotated member would require shear.
    gx=axis(a,"scale",0,top);start=gx.at("to").get<std::array<float,2>>();from=gx.at("from").get<std::array<float,2>>();
    begin(a,{a,b},"scale",0,gx.at("to"),.25f);expect(move((start[0]-from[0])*.5f,(start[1]-from[1])*.5f)==true&&close(pos(b),{150,0,0})&&close(scale(b),{1.5f,1,1}),"Aligned group axis scale");cancel();
    w.request("transform",{{"id",b},{"euler",{0,0,45}}});base=get();begin(a,{a,b},"scale",0,gx.at("to"),.25f);expect(move((start[0]-from[0])*.5f,(start[1]-from[1])*.5f)==false&&get()==base,"Group shear rejected atomically");expect(commit()==base,"Rejected gesture creates no history");
    reject([&]{begin(a,{a,123},"scale",3,geometry(a,"scale",top).at("uniform"));});
    base=get();begin(a,{a,b},"scale",3,geometry(a,"scale",top).at("uniform"));expect(move(0,0)==true&&commit()==base,"No-op scale creates no history");
    auto half=top;half["width"]=480;half["height"]=300;const auto full=axis(a,"scale",0,top);const auto smaller=w.request("gizmo",{{"id",a},{"tool","scale"},{"space","local"},{"view",half},{"displayScale",.5f}}).at("axes")[0];
    const auto f=full.at("to").get<std::array<float,2>>(),h=smaller.at("to").get<std::array<float,2>>();expect(std::hypot(f[0]-2*h[0],f[1]-2*h[1])<.02f,"Scale handle stable across render scale");
    auto perspective=top;perspective["ortho"]=false;perspective["camera"]["eye"]={-600,-800,650};perspective["viewport"]["up"]={0,0,1};
    const Vec3 cameraEye{-600,-800,650};const auto look=*TryLookAtRH(cameraEye,{},Up),proj=*TryPerspectiveRH_NO(DegreesToRadians(51.f),960.f/600.f,5,8500);
    const float handleLength=2*Length(cameraEye)*std::tan(DegreesToRadians(51.f)*.5f)/600.f*66.f;
    for(size_t i=0;i<3;++i){
        const auto handle=axis(a,"scale",static_cast<int>(i),perspective);const auto pixel=handle.at("to").get<std::array<float,2>>();
        Vec3 direction{};direction[i]=i==0?-1.f:1.f;
        const auto target=TryProject(direction*handleLength*1.4f,proj*look,{0,0,960,600});expect(target.has_value(),"Perspective scale projected target");
        begin(a,{a},"scale",static_cast<int>(i),handle.at("to"),0,perspective);
        Vec3 expected{-1,2,3};expected[i]*=1.4f;
        expect(move(target->pixelDepth.x-pixel[0],target->pixelDepth.y-pixel[1])==true&&close(scale(a),expected),"Perspective scale exact on each signed local axis");cancel();
    }
    // Invalid scale samples retain the last valid state and cannot cross zero.
    begin(a,{a,b},"scale",3,geometry(a,"scale",top).at("uniform"));expect(move(33,0)==true,"Valid group sample");const auto last=get();
    expect(move(-10000,0)==true&&close(scale(a),{-.01f,.02f,.03f}),"Factor clamps away from zero without reflection");expect(move(33,0)==true&&get()==last,"Return to earlier exact group sample");cancel();
    std::cout<<"PASS scale axis/uniform, signed TRS, group pivot, hierarchy, atomic shear rejection, history, snap and render scale\n";
}

void brush_surface_test(){
    World w;create_level(w);
    const auto create=[&](const char* label,Json brush,Json position){return w.request("create",{{"name",label},{"components",{{"brush",brush}}},{"transform",{{"position",position},{"rotation",{0,0,0,1}},{"scale",{1,1,1}}}}}).at("affected").get<uint64_t>();};
    const auto box=Json{{"primitive","box"},{"size",{200,200,200}},{"operation","add"},{"segments",16}};
    const auto a=create("Wall",box,{0,0,0});
    struct Captured {uint32_t preset;std::array<float,4> tint;std::vector<stratum::brush::Vertex> vertices;std::vector<uint32_t> indices;};
    const auto batches=[&](){std::vector<Captured> items;
        const auto capture=[](void* out,uint64_t,float,const StratumBrushSurfaceBatch* values,uint32_t count) noexcept->StratumResult{
            try{auto& result=*static_cast<std::vector<Captured>*>(out);for(uint32_t i=0;i<count;++i){const auto& b=values[i];if(b.stride!=sizeof(stratum::brush::Vertex))return STRATUM_INVALID;const auto* vertices=static_cast<const stratum::brush::Vertex*>(b.vertices);
                result.push_back({b.material,{b.tint[0],b.tint[1],b.tint[2],b.tint[3]},{vertices,vertices+b.vertex_count},{b.indices,b.indices+b.index_count}});}return STRATUM_OK;}catch(...){return STRATUM_FAILED;}};
        expect(w.brush_surface_batches(capture,&items)==STRATUM_OK,"Surface batches");return items;};
    expect(batches().empty(),"Legacy brush path unchanged");
    const auto original=w.request("export",Json::object()).at("scene");
    const Json surface={{"preset","brick"},{"tint",{1,.5,.25}},{"repeat",{2,3}},{"offset",{.25,.5}},{"rotation",90}};
    w.request("brushSurface",{{"id",a},{"face",1},{"surface",surface}});
    auto draws=batches();expect(draws.size()==2,"One painted face and remaining gray faces");
    auto brick=std::ranges::find(draws,STRATUM_PREVIEW_BRICK,&Captured::preset);expect(brick!=draws.end(),"Textured face batch");
    expect(brick->tint==std::array<float,4>{1,.5,.25,1},"RGB copied into draw");
    for(const auto& v:brick->vertices){expect(v.normal[2]>.99f,"Only source top face painted");
        // +Z planar basis from existing tessellator: U=Y/100,V=-X/100.
        expect(std::abs(v.uv[0]-(3*v.position[0]/100+.25f))<.0001f&&std::abs(v.uv[1]-(2*v.position[1]/100+.5f))<.0001f,"Native repeat/rotation/offset");}
    for(const auto& b:draws)for(auto i:b.indices)expect(i<b.vertices.size(),"Local material batch indices");
    const auto edited=w.request("export",Json::object()).at("scene");
    auto bad=surface;bad["repeat"]={0,1};reject([&]{w.request("brushSurface",{{"id",a},{"face",1},{"surface",bad}});});
    reject([&]{w.request("brushSurface",{{"id",a},{"face",99},{"surface",surface}});});
    reject([&]{w.request("component",{{"id",a},{"key","brush"},{"action","update"},{"values",{{"segments",20}}}});});
    expect(w.request("export",Json::object()).at("scene")==edited,"Rejected edits atomic");
    w.request("undo",Json::object());expect(batches().empty()&&w.request("export",Json::object()).at("scene")==original,"Undo restores legacy mesh");
    w.request("redo",Json::object());expect(batches().size()==2,"Redo restores surface batches");
    auto cutter=box;cutter["operation"]="subtract";cutter["order"]=1;cutter["size"]={50,300,300};
    create("Cut",cutter,{0,0,0});draws=batches();brick=std::ranges::find(draws,STRATUM_PREVIEW_BRICK,&Captured::preset);
    expect(brick!=draws.end()&&brick->indices.size()>12,"CSG fragments preserve source face material");
    for(const auto& v:brick->vertices)expect(v.normal[2]>.99f&&std::abs(v.position[0])>=24.99f,"Cut removes top center, not face assignment");
    const auto scene=w.request("export",Json::object()).at("scene");w.request("load",{{"project",project},{"scene",scene}});
    expect(w.request("export",Json::object()).at("scene")==scene&&batches().size()==2,"Surface save/load");
    const auto loaded=w.request("get",Json::object()).at("entities").at(0).at("id");
    w.request("brushSurface",{{"id",loaded},{"resetAll",true}});expect(batches().empty(),"Reset removes overrides");
    std::cout<<"PASS brush surfaces: legacy, source faces, CSG, UV, validation, undo/redo and reload\n";
}
int main(int argc,char** argv) {
    try {
        if(argc==3&&std::string_view(argv[1])=="gallery"){preview_gallery(argv[2]);return 0;}
        if(argc!=2)return 2;
        const std::string_view name(argv[1]);
        if(name=="hierarchy")hierarchy();
        else if(name=="components")components_test();
        else if(name=="material_hover")material_hover_test();
        else if(name=="brush_surface")brush_surface_test();
        else if(name=="persistence")persistence();
        else if(name=="transforms")transforms();
        else if(name=="editing")editing();
        else if(name=="focus")focus_bounds();
        else if(name=="selection")selection_test();
        else if(name=="translate")translate_test();
        else if(name=="rotation")rotation_test();
        else if(name=="scale_group")scale_group_test();
        else return 2;
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
