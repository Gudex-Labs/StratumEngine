#include "world.hpp"

#include <cmath>
#include <iostream>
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
    w.request("component",{{"id",id},{"key","visibility"},{"action","add"}});
    w.request("component",{{"id",id},{"key","visibility"},{"action","update"},{"values",{{"visible",false}}}});
    value={};
    expect(w.visit(draw,&value)==STRATUM_OK&&!value.entity,"Hidden mesh must not draw");
    w.request("component",{{"id",id},{"key","mesh"},{"action","remove"}});
    expect(!w.request("get",Json::object()).at("entities").at(0).at("components").contains("mesh"),"Component removal");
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
    auto top=view;top["ortho"]=true;top["camera"]["eye"]={0,0,700};top["viewport"]["up"]={1,0,0};
    expect(w.request("pick",{{"view",top},{"pixel",{320,180}}})==id,"Top ortho picking");
    w.request("saved",{{"revision",state.at("revision")}});
    const auto args=Json{{"id",id},{"axis",0},{"tool","translate"},{"space","world"},{"view",view},{"start",{320,180}},{"snap",10}};
    const auto gizmo=w.request("gizmo",args);
    const auto& axis=gizmo.at("axes").at(0);
    const auto dx=axis.at("to").at(0).get<float>()-axis.at("from").at(0).get<float>();
    const auto dy=axis.at("to").at(1).get<float>()-axis.at("from").at(1).get<float>();
    w.request("gizmoBegin",args);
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
}
int main(int argc,char** argv) {
    try {
        if(argc!=2)return 2;
        const std::string_view name(argv[1]);
        if(name=="hierarchy")hierarchy();
        else if(name=="components")components_test();
        else if(name=="persistence")persistence();
        else if(name=="transforms")transforms();
        else if(name=="editing")editing();
        else return 2;
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
