#include "world.hpp"
#include "brush_components.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace stratum::world {
namespace {
using namespace math;

void check(bool value,const char* message) {
    if(!value) throw std::invalid_argument(message);
}
uint64_t integer(const Json& value,uint64_t max) {
    check(value.is_number_integer(),"Expected integer");
    if(value.is_number_unsigned()) {
        const auto n=value.get<uint64_t>();
        check(n<=max,"Integer out of range");
        return n;
    }
    const auto n=value.get<int64_t>();
    check(n>=0&&static_cast<uint64_t>(n)<=max,"Integer out of range");
    return static_cast<uint64_t>(n);
}
std::string name(const Json& value) {
    auto s=value.get<std::string>();
    check(!s.empty()&&s.size()<=128&&std::ranges::none_of(s,[](unsigned char c){return c<32||c==127;}),
          "Expected a name of 1–128 UTF-8 bytes without control characters");
    return s;
}
std::string identifier(const Json& value) {
    auto s=value.get<std::string>();
    check(s.size()==36,"Expected UUID");
    for(size_t i=0;i<s.size();++i) {
        const auto c=s[i];
        check((i==8||i==13||i==18||i==23)?c=='-':(c>='0'&&c<='9')||(c>='a'&&c<='f'),"Invalid UUID");
    }
    return s;
}
float scalar(const Json& value,float lo,float hi) {
    check(value.is_number(),"Expected numeric property");
    const auto n=value.get<double>();
    check(std::isfinite(n)&&n>=lo&&n<=hi,"Numeric property out of range");
    return static_cast<float>(n);
}
template<size_t N> std::array<float,N> vector(const Json& value,float lo,float hi) {
    check(value.is_array()&&value.size()==N,"Unexpected vector size");
    std::array<float,N> result{};
    for(size_t i=0;i<N;++i) result[i]=scalar(value.at(i),lo,hi);
    return result;
}
Json vec(Vec3 v) {return Json::array({v.x,v.y,v.z});}
Json matrix(const Mat4& value) {
    std::array<float,16> m{};
    std::copy_n(value.data(),m.size(),m.data());
    return m;
}
Transform transform(const Json& j) {
    const auto p=vector<3>(j.at("position"),-1e6f,1e6f);
    const auto q=vector<4>(j.at("rotation"),-2,2);
    const auto s=vector<3>(j.at("scale"),-1000,1000);
    check(std::ranges::all_of(s,[](float n){return std::abs(n)>=0.001f;}),"Scale cannot be zero or nearly singular");
    const auto unit=TryNormalize(Quaternion{q[0],q[1],q[2],q[3]});
    check(unit.has_value(),"Invalid quaternion");
    return {{p[0],p[1],p[2]},*unit,{s[0],s[1],s[2]}};
}
Json transform_json(const Transform& t) {
    const auto& q=t.orientation;
    return {{"position",vec(t.position)},{"rotation",Json::array({q.x,q.y,q.z,q.w})},{"scale",vec(t.scale)}};
}

struct Component {
    std::string_view key;
    std::string_view label;
    Json defaults;
    Json fields;
    Json (*validate)(const Json&);
};
const std::array components{
    Component{"mesh","Mesh Renderer",{{"primitive","cube"},{"asset",""},{"tint",Json::array({0.75,0.78,0.82,1})}},
      Json::array({{{"key","primitive"},{"label","Primitive"},{"type","enum"},{"options",Json::array({"cube","sphere","plane"})}},
                   {{"key","tint"},{"label","Tint"},{"type","color"}}}),
      [](const Json& j)->Json {
          const auto kind=j.at("primitive").get<std::string>();
          check(kind=="cube"||kind=="sphere"||kind=="plane","Unknown mesh primitive");
          const auto asset=j.value("asset",std::string{});
          check(asset.size()<=64&&std::ranges::all_of(asset,[](unsigned char c){
              return (c>='0'&&c<='9')||(c>='a'&&c<='z')||c==':'||c=='-';
          }),"Invalid mesh asset reference");
          return {{"primitive",kind},{"asset",asset},{"tint",vector<4>(j.at("tint"),0,1)}};
      }},
    Component{"camera","Camera",{{"fov",51.0},{"near",5.0},{"far",8500.0},{"orthographic",false},{"halfHeight",305.0}},
      Json::array({{{"key","fov"},{"label","Vertical FOV"},{"type","number"}},
                   {{"key","near"},{"label","Near Clip"},{"type","number"}},
                   {{"key","far"},{"label","Far Clip"},{"type","number"}},
                   {{"key","orthographic"},{"label","Orthographic"},{"type","bool"}},
                   {{"key","halfHeight"},{"label","Ortho Half Height"},{"type","number"}}}),
      [](const Json& j)->Json {
          const auto near=scalar(j.at("near"),0.01f,100000),far=scalar(j.at("far"),0.01f,1000000);
          check(far>near,"Camera far plane must exceed near plane");
          return {{"fov",scalar(j.at("fov"),1,179)},{"near",near},{"far",far},
                  {"orthographic",j.at("orthographic").get<bool>()},{"halfHeight",scalar(j.at("halfHeight"),0.01f,100000)}};
      }},
    Component{"brush","Brush",{{"primitive","box"},{"operation","add"},{"asset",""},{"size",Json::array({100,100,100})},
              {"segments",16},{"order",0},{"group","Geometry"},{"edits",Json::array()}},
      Json::array({{{"key","group"},{"label","CSG Group"},{"type","string"}},
                   {{"key","order"},{"label","CSG Order"},{"type","number"}},
                   {{"key","segments"},{"label","Segments / Steps"},{"type","number"}},
                   {{"key","operation"},{"label","Operation"},{"type","enum"},{"options",Json::array({"add","subtract","intersect"})}}}),
      validate_brush},
    Component{"visibility","Visibility",{{"visible",true}},
      Json::array({{{"key","visible"},{"label","Visible"},{"type","bool"}}}),
      [](const Json& j)->Json {return {{"visible",j.at("visible").get<bool>()}};}},
};
const Component& component(std::string_view key) {
    const auto found=std::ranges::find(components,key,&Component::key);
    check(found!=components.end(),"Unknown component type");
    return *found;
}
Json properties(const Json& value) {
    check(value.is_object()&&value.size()<=components.size(),"Malformed components");
    Json result=Json::object();
    for(const auto& [key,data]:value.items()) result[key]=component(key).validate(data);
    return result;
}
Json metadata() {
    Json result=Json::array();
    for(const auto& desc:components)
        result.push_back({{"key",desc.key},{"label",desc.label},{"default",desc.defaults},{"fields",desc.fields}});
    return result;
}
}

void World::require_open() const {
    if(id_.empty()) throw std::logic_error("No level is open");
}
uint64_t World::handle(uint32_t id) const noexcept {
    return id?(uint64_t{epoch_}<<28)|id:0;
}
uint32_t World::resolve(const Json& value,bool root) const {
    const auto input=integer(value,9007199254740991ULL);
    if(!input&&root) return 0;
    const auto id=static_cast<uint32_t>(input&idLimit);
    check((input>>28)==epoch_&&entities_.contains(id),"Unknown or stale entity handle");
    return id;
}

void World::update() {
    if(!transformsDirty_) return;
    // Kahn traversal avoids stack growth for deep hierarchies and discovers both cycles and missing parents.
    std::map<uint32_t,std::vector<uint32_t>> children;
    std::vector<uint32_t> traversal;
    traversal.reserve(entities_.size());
    for(const auto& [id,e]:entities_) {
        if(!e.parent) traversal.push_back(id);
        else {
            check(entities_.contains(e.parent),"Missing parent");
            children[e.parent].push_back(id);
        }
    }
    for(size_t i=0;i<traversal.size();++i) {
        const auto id=traversal[i];
        auto& e=entities_.at(id);
        const auto local=math::TryToMatrix(e.local);
        check(local.has_value(),"Invalid local transform");
        e.matrix=e.parent?entities_.at(e.parent).matrix * *local:*local;
        check(math::IsAffine(e.matrix)&&math::TryNormalMatrix(e.matrix).has_value(),"World transform is non-finite or singular");
        e.enabled=e.active&&(!e.parent||entities_.at(e.parent).enabled);
        const auto descendants=children.find(id);
        if(descendants!=children.end()) traversal.insert(traversal.end(),descendants->second.begin(),descendants->second.end());
    }
    check(traversal.size()==entities_.size(),"Cyclic entity hierarchy");
    order_=std::move(traversal);
    rebuild_brushes();
    transformsDirty_=false;
}
void World::rebuild_brushes() {
    Json fingerprint=Json::array();
    struct Node {uint32_t id;int order;};
    std::vector<Node> nodes;
    for(const auto& [id,e]:entities_) {
        if(!e.enabled||!e.components.contains("brush")||
           (e.components.contains("visibility")&&!e.components.at("visibility").at("visible").get<bool>()))continue;
        const auto& spec=e.components.at("brush");
        fingerprint.push_back({id,matrix(e.matrix),spec});
        nodes.push_back({id,spec.at("order").get<int>()});
    }
    const auto key=fingerprint.dump();
    if(key==brushKey_)return;
    check(nodes.size()<=128,"World brush budget exceeded");
    std::stable_sort(nodes.begin(),nodes.end(),[](const Node& a,const Node& b){return a.order<b.order;});
    auto sources=std::make_shared<std::map<uint32_t,brush::Solid>>();
    std::map<std::string,brush::Solid> groups;
    for(const auto node:nodes) {
        const auto& e=entities_.at(node.id);
        const auto& spec=e.components.at("brush");
        auto local=generate_brush(spec);
        if(!brush::closed(local))throw std::invalid_argument("Brush source is not closed");
        auto placed=brush::transformed(local,e.matrix);
        sources->emplace(node.id,std::move(local));
        auto& group=groups[spec.at("group").get<std::string>()];
        const auto& kind=spec.at("operation");
        const auto operation=kind=="subtract"?brush::Operation::subtract:kind=="intersect"?brush::Operation::intersect:brush::Operation::unite;
        group=brush::combine(group,placed,operation);
    }
    auto mesh=std::make_shared<brush::Mesh>();
    for(const auto& [_,solid]:groups) {
        const auto part=brush::tessellate(solid);
        const auto offset=static_cast<uint32_t>(mesh->vertices.size());
        check(mesh->vertices.size()+part.vertices.size()<=200000,"World brush mesh exceeds vertex budget");
        mesh->vertices.insert(mesh->vertices.end(),part.vertices.begin(),part.vertices.end());
        for(const auto index:part.indices)mesh->indices.push_back(index+offset);
    }
    ++meshVersion_;
    generated_=std::move(mesh);
    brushSources_=std::move(sources);
    brushKey_=key;
}

StratumResult World::brush_mesh(StratumWorldBrushReply callback,void* context) {
    if(id_.empty())return STRATUM_NOT_FOUND;
    update();
    const auto* mesh=generated_.get();
    StratumWorldBrushMesh result{mesh?mesh->vertices.data():nullptr,mesh?mesh->indices.data():nullptr,
        mesh?static_cast<uint32_t>(mesh->vertices.size()):0u,mesh?static_cast<uint32_t>(mesh->indices.size()):0u,
        sizeof(brush::Vertex),(uint64_t{epoch_}<<32)|meshVersion_,gridStep_};
    return callback(context,&result);
}
void World::replace(std::string project,std::string id,std::string title,Entities entities,uint32_t next,bool saved) {
    check(epoch_<0x1ffffff,"World handle generation exhausted");
    check(project_.empty()||project_==project,"World belongs to another project");
    World candidate;
    candidate.project_=std::move(project);
    candidate.id_=std::move(id);
    candidate.name_=std::move(title);
    candidate.entities_=std::move(entities);
    candidate.next_=next;
    candidate.epoch_=epoch_+1;
    candidate.dirty_=!saved;
    if(saved)candidate.savedTag_=0;
    candidate.transformsDirty_=true;
    candidate.update();
    *this=std::move(candidate);
}
Json World::serialize() const {
    Json items=Json::array();
    for(const auto& [id,e]:entities_) items.push_back({{"id",id},{"name",e.name},{"parent",e.parent},
        {"active",e.active},{"transform",transform_json(e.local)},{"components",e.components}});
    return {{"format","StratumScene"},{"version",1},{"id",id_},{"name",name_},{"nextEntity",next_},{"entities",std::move(items)}};
}
Json World::snapshot() {
    update();
    Json items=Json::array();
    for(const auto id:order_) {
        const auto& e=entities_.at(id);
        const auto angles=TryToEuler(e.local.orientation);
        const Json rotation=angles?Json::array({RadiansToDegrees(angles->roll),RadiansToDegrees(angles->pitch),RadiansToDegrees(angles->yaw)}):Json::array();
        items.push_back({{"id",handle(id)},{"stableId",id},{"parent",handle(e.parent)},{"name",e.name},
            {"active",e.active},{"effectiveActive",e.enabled},{"transform",transform_json(e.local)},
            {"euler",rotation},{"model",matrix(e.matrix)},{"components",e.components},
            {"tint",e.components.contains("mesh")?e.components.at("mesh").at("tint"):Json::array({1,1,1,1})},
            {"textured",false},{"grid",false}});
    }
    return {{"id",id_},{"name",name_},{"revision",revision_},{"dirty",dirty_},{"undo",!undo_.empty()},{"redo",!redo_.empty()},{"entities",std::move(items)}};
}

uint32_t World::mutate(std::string_view command,const Json& args) {
    uint32_t result{};
    if(command=="clear") {
        entities_.clear();
    } else if(command=="create"||command=="duplicate") {
        check(next_<idLimit&&entities_.size()<entityLimit,"World entity capacity reached");
        result=next_++;
        Entity e;
        if(command=="duplicate") {
            e=entities_.at(resolve(args.at("id")));
            if(args.contains("name")) e.name=name(args.at("name"));
        } else {
            e.name=name(args.at("name"));
            if(args.contains("parent")) e.parent=resolve(args.at("parent"),true);
            if(args.contains("transform")) e.local=transform(args.at("transform"));
            if(args.contains("components")) e.components=properties(args.at("components"));
            if(args.contains("primitive")) {
                auto mesh=component("mesh").defaults;
                mesh["primitive"]=args.at("primitive");
                e.components["mesh"]=component("mesh").validate(mesh);
            }
        }
        entities_.emplace(result,std::move(e));
    } else {
        const auto id=resolve(args.at("id"));
        result=id;
        auto& e=entities_.at(id);
        if(command=="destroy") {
            // Removals discard the complete subtree, preserving valid surviving references.
            std::vector<uint32_t> removed{id};
            for(const auto child:order_) {
                const auto parent=entities_.at(child).parent;
                if(parent && std::ranges::find(removed,parent)!=removed.end()) removed.push_back(child);
            }
            for(const auto item:removed) entities_.erase(item);
            result=0;
        } else if(command=="rename") {
            e.name=name(args.at("name"));
        } else if(command=="active") {
            e.active=args.at("active").get<bool>();
        } else if(command=="transform") {
            auto requested=transform_json(e.local);
            for(const auto* field:{"position","rotation","scale"})
                if(args.contains(field)) requested[field]=args.at(field);
            if(args.contains("euler")) {
                const auto a=vector<3>(args.at("euler"),-36000,36000);
                const auto q=TryFromEuler({DegreesToRadians(a[0]),DegreesToRadians(a[1]),DegreesToRadians(a[2])});
                check(q.has_value(),"Invalid Euler rotation");
                requested["rotation"]=Json::array({q->x,q->y,q->z,q->w});
            }
            e.local=transform(requested);
        } else if(command=="parent") {
            const auto parent=resolve(args.at("parent"),true);
            for(auto current=parent;current;current=entities_.at(current).parent)
                check(current!=id,"Cyclic entity hierarchy");
            if(args.value("keepWorld",true)&&parent!=e.parent) {
                auto local=e.matrix;
                if(parent) {
                    math::Mat4 inverse;
                    check(TryInverseAffine(entities_.at(parent).matrix,inverse),"Parent transform is not invertible");
                    local=inverse * local;
                }
                const auto decomposed=TryDecomposeTRS(local);
                check(decomposed.has_value(),"Cannot preserve world transform as local TRS");
                e.local=transform(transform_json(*decomposed));
            }
            e.parent=parent;
        } else if(command=="brushEdit") {
            check(e.components.contains("brush"),"Entity has no Brush");
            auto data=e.components.at("brush");
            data["edits"].push_back(args.at("edit"));
            e.components["brush"]=validate_brush(data);
            // Validate inactive sources as well. Their geometry is omitted from the CSG result.
            (void)generate_brush(e.components.at("brush"));
        } else if(command=="component") {
            const auto key=args.at("key").get<std::string>();
            const auto& definition=component(key);
            const auto action=args.at("action").get<std::string>();
            if(action=="add") {
                check(!e.components.contains(key),"Component already exists");
                e.components[key]=definition.defaults;
            } else if(action=="remove") {
                check(e.components.erase(key)==1,"Component not found");
            } else if(action=="update"||action=="reset") {
                check(e.components.contains(key),"Component not found");
                auto data=action=="reset"?definition.defaults:e.components.at(key);
                if(action=="update") {
                    const auto& changes=args.at("values");
                    check(changes.is_object(),"Expected component properties");
                    for(const auto& [field,value]:changes.items()) {
                        check(data.contains(field),"Unknown component property");
                        data[field]=value;
                    }
                }
                e.components[key]=definition.validate(data);
            } else throw std::invalid_argument("Unknown component action");
        } else throw std::invalid_argument("Unknown world action");
    }
    transformsDirty_=true;
    update();
    return result;
}

World::Snapshot World::remember() const {return {std::make_shared<Entities>(entities_),tag_};}
void World::restore(const Snapshot& before) {
    entities_=*before.entities;
    tag_=before.tag;
    transformsDirty_=true;
    update();
}
void World::push(std::deque<Snapshot>& history,Snapshot entry) {
    // Protect interactive memory use for large worlds.
    size_t total=entry.entities->size();
    for(const auto& record:history)total+=record.entities->size();
    while(!history.empty()&&(history.size()>=32||total>10000)) {
        total-=history.front().entities->size();
        history.pop_front();
    }
    history.push_back(std::move(entry));
}

Json World::request(std::string_view command,const Json& args) {
    check(args.is_object(),"World arguments must be an object");
    if(command=="get") return id_.empty()?Json(nullptr):snapshot();
    if(command=="exists") {
        if(id_.empty())return false;
        try{(void)resolve(args.at("id"));return true;}catch(const std::exception&){return false;}
    }
    if(command=="find") {
        require_open();
        const auto value=name(args.at("name"));
        Json matches=Json::array();
        for(const auto& [id,e]:entities_)if(e.name==value)matches.push_back(handle(id));
        return matches;
    }
    if(command=="metadata") return metadata();
    if(gesture_&&(command=="new"||command=="load"||command=="unload"))throw std::logic_error("Finish the active transform first");
    if(command=="new") {
        replace(identifier(args.at("project")),identifier(args.at("id")),name(args.at("name")),{},1,false);
        return snapshot();
    }
    if(command=="load") {
        const auto& scene=args.at("scene");
        check(scene.at("format")=="StratumScene"&&integer(scene.at("version"),1)==1,"Unsupported Stratum scene version");
        const auto& items=scene.at("entities");
        check(items.is_array()&&items.size()<=entityLimit,"Invalid scene entity list");
        const auto next=static_cast<uint32_t>(integer(scene.at("nextEntity"),idLimit));
        check(next>0,"Invalid next entity ID");
        Entities entities;
        for(const auto& item:items) {
            const auto id=static_cast<uint32_t>(integer(item.at("id"),idLimit));
            check(id>0&&id<next&&!entities.contains(id),"Duplicate or invalid serialized ID");
            Entity e;
            e.name=name(item.at("name"));
            e.parent=static_cast<uint32_t>(integer(item.at("parent"),idLimit));
            e.active=item.at("active").get<bool>();
            e.local=transform(item.at("transform"));
            e.components=properties(item.at("components"));
            entities.emplace(id,std::move(e));
        }
        replace(identifier(args.at("project")),identifier(scene.at("id")),name(scene.at("name")),std::move(entities),next,true);
        return snapshot();
    }
    require_open();
    if(command=="grid") {
        const auto value=integer(args.at("step"),1000);
        constexpr std::array steps{1u,5u,10u,25u,50u,100u,500u,1000u};
        check(std::ranges::find(steps,value)!=steps.end(),"Unsupported grid interval");
        gridStep_=static_cast<float>(value);
        return true;
    }
    if(command=="brushInfo") {
        const auto& e=entities_.at(resolve(args.at("id")));
        check(e.components.contains("brush"),"Entity has no Brush");
        const auto solid=generate_brush(e.components.at("brush"));
        const auto box=brush::bounds(solid);
        return {{"faces",solid.size()},{"edges",brush::edges(solid).size()},{"vertices",brush::points(solid).size()},
                {"bounds",{{"min",{box.min.x,box.min.y,box.min.z}},{"max",{box.max.x,box.max.y,box.max.z}}}}};
    }
    if(command=="pick"||command=="place"||command=="gizmo"||command=="brushPick"||command=="brushOutline")return view_action(command,args);
    if(command.starts_with("gizmo"))return gesture_action(command,args);
    if(gesture_)throw std::logic_error("Finish the active transform first");
    if(command=="export") return {{"scene",serialize()},{"revision",revision_}};
    if(command=="saved") {
        if(integer(args.at("revision"),revision_)==revision_) {savedTag_=tag_;dirty_=false;}
        return snapshot();
    }
    if(command=="unload") {
        replace(project_,"","",{},1,true);
        return nullptr;
    }
    World candidate=*this;
    const auto before=remember();
    uint32_t affected{};
    if(command=="undo"||command=="redo") {
        auto& source=command=="undo"?candidate.undo_:candidate.redo_;
        auto& destination=command=="undo"?candidate.redo_:candidate.undo_;
        if(source.empty())return snapshot();
        candidate.restore(source.back());
        source.pop_back();
        candidate.push(destination,before);
        ++candidate.revision_;
    } else {
        if(command=="batch") {
            const auto& edits=args.at("edits");
            check(edits.is_array()&&!edits.empty()&&edits.size()<=128,"Invalid edit batch");
            for(const auto& edit:edits)
                affected=candidate.mutate(edit.at("command").get<std::string>(),edit.at("args"));
        } else affected=candidate.mutate(command,args);
        candidate.push(candidate.undo_,before);
        candidate.redo_.clear();
        candidate.tag_=++candidate.revision_;
    }
    candidate.dirty_=candidate.tag_!=candidate.savedTag_;
    auto result=candidate.snapshot();
    result["affected"]=candidate.handle(affected);
    *this=std::move(candidate);
    return result;
}

namespace {
Vec3 position(const Mat4& matrix) {return {matrix(0,3),matrix(1,3),matrix(2,3)};}
Vec3 to_vec(const Json& input,float extent) {
    const auto a=vector<3>(input,-extent,extent);
    return {a[0],a[1],a[2]};
}
struct EditorView {
    Mat4 vp;
    Viewport pixels;
    Vec3 eye,outward;
    float worldPerPixel;
};
EditorView editor_view(const Json& frame,Vec3 origin) {
    const auto& camera=frame.at("camera");
    const auto& flags=frame.at("viewport");
    const auto eye=to_vec(camera.at("eye"),100000);
    const auto target=to_vec(camera.at("target"),100000);
    const auto up=to_vec(flags.at("up"),1);
    const float w=scalar(frame.at("width"),16,1280),h=scalar(frame.at("height"),16,960);
    const auto view=TryLookAtRH(eye,target,up);
    const auto outward=TryNormalize(eye-target);
    check(view&&outward,"Degenerate editor camera");
    const auto fov=DegreesToRadians(scalar(flags.at("fov"),25,100));
    const auto half=scalar(camera.at("orthoHalfHeight"),5,5000);
    const bool ortho=frame.at("ortho").get<bool>();
    const auto p=ortho?TryOrthographicRH_NO(-half*w/h,half*w/h,-half,half,5,7000):
                       TryPerspectiveRH_NO(fov,w/h,5,8500);
    check(p.has_value(),"Invalid editor projection");
    const auto depth=Dot(eye-origin,*outward);
    return {*p * *view,{0,0,w,h},eye,*outward,
            2*(ortho?half:std::max(5.0f,depth)*std::tan(fov*0.5f))/h};
}
struct AxisProjection {
    Vec3 direction;
    Vec2 from,to;
    float units;
    bool visible;
    std::vector<std::array<float,2>> ring;
};
AxisProjection editor_axis(const EditorView& view,const Mat4& matrix,size_t index,bool local,bool rotate) {
    const Vec3 worldAxes[]{Forward,Left,Up};
    const auto direction=local?TryNormalize(TransformDirection(matrix,worldAxes[index])):std::optional{worldAxes[index]};
    check(direction.has_value(),"Degenerate local axis");
    const auto center=position(matrix);
    const auto start=TryProject(center,view.vp,view.pixels);
    const float units=view.worldPerPixel*66;
    const auto end=TryProject(center+units * *direction,view.vp,view.pixels);
    if(!start||!end||start->pixelDepth.z<0||start->pixelDepth.z>1) return {*direction,{},{},units,false,{}};
    const Vec2 from{start->pixelDepth.x,start->pixelDepth.y};
    Vec2 to{end->pixelDepth.x,end->pixelDepth.y};
    std::vector<std::array<float,2>> ring;
    if(rotate) {
        const auto a=TryNormalize(Cross(*direction,std::abs(direction->z)<0.85f?Up:Forward));
        const auto b=Cross(*direction,*a);
        for(int i=0;i<=48;++i) {
            const float angle=Tau<float>*static_cast<float>(i)/48;
            const auto point=TryProject(center+units*(std::cos(angle) * *a+std::sin(angle)*b),view.vp,view.pixels);
            if(!point||point->pixelDepth.z<0||point->pixelDepth.z>1) return {*direction,from,to,units,false,{}};
            ring.push_back({point->pixelDepth.x,point->pixelDepth.y});
        }
        return {*direction,from,to,units,true,std::move(ring)};
    }
    return {*direction,from,to,units,LengthSquared(to-from)>36,std::move(ring)};
}
HitResult primitive_hit(const Ray& local,const Json& kind) {
    if(kind=="sphere") return Intersect(local,Sphere{{},50});
    if(kind=="plane") {
        if(local.direction.z>=0) return {};
        const auto hit=Intersect(local,Plane{Up,0.4f});
        return std::abs(hit.point.x)<=500&&std::abs(hit.point.y)<=500?hit:HitResult{};
    }
    return Intersect(local,Aabb{{-50,-50,-50},{50,50,50}});
}
}

Json World::view_action(std::string_view command,const Json& args) {
    if(command=="brushPick"||command=="brushOutline") {
        const auto& e=entities_.at(resolve(args.at("id")));
        check(e.components.contains("brush"),"Entity has no Brush");
        const auto shape=generate_brush(e.components.at("brush"));
        const auto view=editor_view(args.at("view"),position(e.matrix));

        const auto mode=args.at("mode").get<std::string>();
        const auto screen=[&](DVec3 src)->std::optional<Vec2>{
            const auto floatPoint=TryToFloat(src);
            if(!floatPoint)return std::nullopt;
            const auto world=TryTransformPointAffine(e.matrix,*floatPoint);
            if(!world)return std::nullopt;
            const auto projection=TryProject(*world,view.vp,view.pixels);
            if(!projection||projection->pixelDepth.z<0||projection->pixelDepth.z>1)return std::nullopt;
            return Vec2{projection->pixelDepth.x,projection->pixelDepth.y};
        };
        if(command=="brushOutline") {
            const auto vertices=brush::points(shape);
            const auto edges=brush::edges(shape);
            const auto index=integer(args.at("index"),8191);
            Json selected=Json::array(),outline=Json::array();
            const auto segment=[&](DVec3 a,DVec3 b)->Json {
                const auto first=screen(a),second=screen(b);
                if(!first||!second)return nullptr;
                return Json::array({Json::array({first->x,first->y}),Json::array({second->x,second->y})});
            };
            for(const auto& [a,b]:edges) {
                auto line=segment(vertices[a],vertices[b]);
                if(!line.is_null())outline.push_back(std::move(line));
            }
            if(mode=="face"&&index<shape.size()) {
                for(const auto vertex:shape[index].points) {
                    const auto p=screen(vertex);
                    if(!p){selected.clear();break;}
                    selected.push_back({p->x,p->y});
                }
            }else if(mode=="edge"&&index<edges.size()){
                const auto [a,b]=edges[index];
                const auto line=segment(vertices[a],vertices[b]);
                if(!line.is_null())selected=line;
            }else if(mode=="vertex"&&index<vertices.size()){
                if(const auto p=screen(vertices[index]))selected.push_back({p->x,p->y});
            }
            return {{"width",view.pixels.width},{"height",view.pixels.height},{"edges",std::move(outline)},{"selected",std::move(selected)}};
        }
        const auto xy=vector<2>(args.at("pixel"),0,1280);
        const Vec2 point{xy[0],xy[1]};
        double best=64;
        Json result=nullptr;
        if(mode=="face") {
            const auto ray=TryScreenRay(point,view.vp,view.pixels);
            Mat4 inverse;
            if(!ray||!TryInverseAffine(e.matrix,inverse))return nullptr;
            const auto origin=TryTransformPointAffine(inverse,ray->origin);
            const auto local=origin?TryRay(*origin,TransformDirection(inverse,ray->direction)):std::nullopt;
            if(!local)return nullptr;
            best=std::numeric_limits<double>::max();
            for(size_t i=0;i<shape.size();++i) {
                const auto& p=shape[i].points;
                for(size_t j=1;j+1<p.size();++j) {
                    const auto a=TryToFloat(p[0]),b=TryToFloat(p[j]),c=TryToFloat(p[j+1]);
                    if(!a||!b||!c)continue;
                    const auto hit=Intersect(*local,Triangle{*a,*b,*c},FaceCull::back);
                    if(hit.status==QueryStatus::hit&&hit.t<best){best=hit.t;result=i;}
                }
            }
        }else {
            const auto vertices=brush::points(shape);
            if(mode=="vertex") {
                for(size_t i=0;i<vertices.size();++i)if(const auto p=screen(vertices[i])) {
                    const auto distance=LengthSquared(point-*p);
                    if(distance<best){best=distance;result=i;}
                }
            }else if(mode=="edge") {
                const auto edges=brush::edges(shape);
                for(size_t i=0;i<edges.size();++i) {
                    const auto a=screen(vertices[edges[i].first]),b=screen(vertices[edges[i].second]);
                    if(!a||!b||LengthSquared(*b-*a)<1)continue;
                    const auto u=*b-*a;
                    const auto t=std::clamp(Dot(point-*a,u)/LengthSquared(u),0.f,1.f);
                    const auto distance=LengthSquared(point-(*a+t*u));
                    if(distance<best){best=distance;result=i;}
                }
            }else throw std::invalid_argument("Unknown Brush selection mode");
        }
        return result;
    }
    if(command=="pick"||command=="place") {
        const auto view=editor_view(args.at("view"),{});
        const auto p=vector<2>(args.at("pixel"),0,1280);
        check(p[0]<=view.pixels.width&&p[1]<=view.pixels.height,"Pixel outside viewport");
        const auto ray=TryScreenRay({p[0],p[1]},view.vp,view.pixels);
        check(ray.has_value(),"Cannot construct picking ray");
        if(command=="place") {
            const auto ground=Intersect(*ray,Plane{Up,0});
            if(ground.status==QueryStatus::hit)return vec(ground.point);
            throw std::invalid_argument("Drop has no intersection with the XY placement plane");
        }
        float best=std::numeric_limits<float>::max();
        uint32_t picked{};
        for(const auto& [id,e]:entities_) {
            if(!e.enabled||(!e.components.contains("mesh")&&!e.components.contains("brush"))||
               (e.components.contains("visibility")&&!e.components.at("visibility").at("visible").get<bool>())) continue;
            Mat4 inverse;
            if(!TryInverseAffine(e.matrix,inverse)) continue;
            const auto o=TryTransformPointAffine(inverse,ray->origin);
            const auto local=o?TryRay(*o,TransformDirection(inverse,ray->direction)):std::nullopt;
            if(!local) continue;
            HitResult hit;
            if(e.components.contains("mesh"))hit=primitive_hit(*local,e.components.at("mesh").at("primitive"));
            else if(brushSources_) {
                const auto it=brushSources_->find(id);
                if(it!=brushSources_->end())for(const auto& polygon:it->second) {
                    const auto& polygonPoints=polygon.points;
                    for(size_t j=1;j+1<polygonPoints.size();++j) {
                        const auto a=TryToFloat(polygonPoints[0]),b=TryToFloat(polygonPoints[j]),c=TryToFloat(polygonPoints[j+1]);
                        if(!a||!b||!c)continue;
                        const auto trial=Intersect(*local,Triangle{*a,*b,*c},FaceCull::back);
                        if(trial.status==QueryStatus::hit&&(hit.status!=QueryStatus::hit||trial.t<hit.t))hit=trial;
                    }
                }
            }
            if(hit.status!=QueryStatus::hit) continue;
            const auto world=TryTransformPointAffine(e.matrix,hit.point);
            if(!world)continue;
            const auto visible=TryProject(*world,view.vp,view.pixels);
            const auto depth=Dot(*world-ray->origin,ray->direction);
            if(visible&&visible->insideClip&&depth>=0&&depth<best){best=depth;picked=id;}
        }
        return handle(picked);
    }
    const auto& e=entities_.at(resolve(args.at("id")));
    const auto view=editor_view(args.at("view"),position(e.matrix));
    const auto local=args.value("space","world")=="local";
    const auto rotate=args.value("tool","translate")=="rotate";
    Json axes=Json::array();
    for(size_t i=0;i<3;++i) {
        const auto axis=editor_axis(view,e.matrix,i,local,rotate);
        if(axis.visible)
            axes.push_back({{"axis",i},{"from",Json::array({axis.from.x,axis.from.y})},
                            {"to",Json::array({axis.to.x,axis.to.y})},{"ring",axis.ring}});
    }
    return {{"width",view.pixels.width},{"height",view.pixels.height},{"axes",std::move(axes)}};
}

Json World::gesture_action(std::string_view command,const Json& args) {
    if(command=="gizmoBegin") {
        check(!gesture_,"A transform is already in progress");
        const auto id=resolve(args.at("id"));
        const auto tool=args.at("tool").get<std::string>();
        check(tool=="translate"||tool=="rotate"||tool=="scale","Unknown transform tool");
        const auto axis=integer(args.at("axis"),2);
        const auto& e=entities_.at(id);
        const auto view=editor_view(args.at("view"),position(e.matrix));
        check(editor_axis(view,e.matrix,axis,args.value("space","world")=="local",tool=="rotate").visible,
              "Transform axis is outside the viewport");
        gesture_=Gesture{remember(),args};
        return true;
    }
    if(command=="gizmoCancel"&&!gesture_) return snapshot();
    check(gesture_.has_value(),"No active transform");
    if(command=="gizmoCancel") {
        restore(gesture_->before);
        gesture_.reset();
        return snapshot();
    }
    if(command=="gizmoCommit") {
        const auto id=resolve(gesture_->settings.at("id"));
        if(transform_json(entities_.at(id).local)!=transform_json(gesture_->before.entities->at(id).local)) {
            push(undo_,gesture_->before);
            redo_.clear();
            tag_=++revision_;
            dirty_=tag_!=savedTag_;
        }
        gesture_.reset();
        return snapshot();
    }
    check(command=="gizmoUpdate","Unknown transform action");
    const auto& options=gesture_->settings;
    const auto id=resolve(options.at("id"));
    const auto tool=options.at("tool").get<std::string>();
    const auto index=static_cast<size_t>(integer(options.at("axis"),2));
    const auto& initial=gesture_->before.entities->at(id);
    const bool localSpace=options.value("space","world")=="local";
    const auto view=editor_view(options.at("view"),position(initial.matrix));
    const auto geometry=editor_axis(view,initial.matrix,index,localSpace,tool=="rotate");
    const auto delta=vector<2>(args.at("delta"),-4000,4000);
    const float step=options.contains("snap")?scalar(options.at("snap"),0,1000):0;
    const auto snapped=[&](float amount){return step>0?std::round(amount/step)*step:amount;};
    auto world=initial.matrix;
    auto local=initial.local;
    if(tool=="rotate") {
        const auto start=vector<2>(options.at("start"),0,1280);
        const Vec2 a{start[0]-geometry.from.x,start[1]-geometry.from.y};
        const Vec2 b{a.x+delta[0],a.y+delta[1]};
        float angle=DegreesToRadians(delta[0]+delta[1]);
        const float facing=Dot(view.outward,geometry.direction);
        if(std::abs(facing)>0.2f&&LengthSquared(a)>16&&LengthSquared(b)>16)
            angle=-std::atan2(a.x*b.y-a.y*b.x,Dot(a,b))*std::copysign(1.0f,facing);
        const auto q=TryAxisAngle(geometry.direction,DegreesToRadians(snapped(RadiansToDegrees(angle))));
        check(q.has_value(),"Invalid gizmo rotation");
        const auto r=TryToMatrix(*q);
        const auto pivot=position(world);
        world=Translation(pivot)*FromLinear(*r)*Translation(-pivot)*world;
    } else {
        const Vec2 screen=geometry.to-geometry.from;
        const auto fraction=Dot(Vec2{delta[0],delta[1]},screen)/LengthSquared(screen);
        if(tool=="translate") {
            world=Translation(geometry.direction*snapped(fraction*geometry.units))*world;
        } else if(localSpace) {
            auto* selected=index==0?&local.scale.x:index==1?&local.scale.y:&local.scale.z;
            *selected*=std::clamp(1+snapped(fraction),0.01f,100.0f);
        } else {
            Vec3 scale{1,1,1};
            auto* selected=index==0?&scale.x:index==1?&scale.y:&scale.z;
            *selected=std::clamp(1+snapped(fraction),0.01f,100.0f);
            const auto pivot=position(world);
            world=Translation(pivot)*Scale(scale)*Translation(-pivot)*world;
        }
    }
    if(tool!="scale"||!localSpace) {
        if(initial.parent) {
            Mat4 inverse;
            check(TryInverseAffine(entities_.at(initial.parent).matrix,inverse),"Non-invertible parent");
            world=inverse*world;
        }
        const auto result=TryDecomposeTRS(world);
        check(result.has_value(),"Transform would introduce shear");
        local=*result;
    }
    World candidate=*this;
    candidate.entities_.at(id).local=transform(transform_json(local));
    candidate.transformsDirty_=true;
    candidate.update();
    *this=std::move(candidate);
    return true;
}

StratumResult World::visit(StratumWorldVisitor visitor,void* payload) {
    if(id_.empty()) return STRATUM_NOT_FOUND;
    update();
    for(const auto id:order_) {
        const auto& e=entities_.at(id);
        if(!e.enabled||!e.components.contains("mesh")||
           (e.components.contains("visibility")&&!e.components.at("visibility").at("visible").get<bool>())) continue;
        const auto& mesh=e.components.at("mesh");
        const auto& kind=mesh.at("primitive");
        const uint32_t primitive=kind=="sphere"?STRATUM_WORLD_SPHERE:kind=="plane"?STRATUM_WORLD_PLANE:STRATUM_WORLD_CUBE;
        StratumWorldDraw draw{handle(id),primitive,{},{}};
        std::copy_n(e.matrix.data(),16,draw.matrix);
        const auto tint=mesh.at("tint").get<std::array<float,4>>();
        std::ranges::copy(tint,draw.tint);
        if(const auto result=visitor(payload,&draw);result!=STRATUM_OK) return result;
    }
    return STRATUM_OK;
}
}
