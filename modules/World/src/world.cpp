#include "world.hpp"
#include <stratum/texture_reference.hpp>
#include <tuple>
#include "brush_components.hpp"
#include "selection_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <set>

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
    Component{"mesh","Mesh Renderer",{{"primitive","cube"},{"asset",""},{"previewMaterial","none"},{"tint",Json::array({0.75,0.78,0.82,1})}},
      Json::array({{{"key","primitive"},{"label","Primitive"},{"type","enum"},{"options",Json::array({"cube","sphere","plane"})}},
                   {{"key","tint"},{"label","Tint"},{"type","color"}},
                   {{"key","previewMaterial"},{"label","Preview material"},{"type","enum"},{"options",Json::array({"none","concrete","brick","steel","asphalt","tile"})}}}),
      [](const Json& j)->Json {
          const auto kind=j.at("primitive").get<std::string>();
          check(kind=="cube"||kind=="sphere"||kind=="plane","Unknown mesh primitive");
          const auto asset=j.value("asset",std::string{});
          check(asset.size()<=64&&std::ranges::all_of(asset,[](unsigned char c){
              return (c>='0'&&c<='9')||(c>='a'&&c<='z')||c==':'||c=='-';
          }),"Invalid mesh asset reference");
          const auto material=j.value("previewMaterial",std::string("none"));
          check(material=="none"||material=="concrete"||material=="brick"||material=="steel"||material=="asphalt"||material=="tile","Unknown preview material");
          Json result={{"primitive",kind},{"asset",asset},{"previewMaterial",material},{"tint",vector<4>(j.at("tint"),0,1)}};
          const auto texture=j.value("texture",std::string{});
          check(materials::valid_texture_id(texture)&&(texture.empty()||material=="none"),"Invalid mesh texture reference");
          if(!texture.empty())result["texture"]=texture;
          const auto link=j.value("materialAsset",std::string{});
          check(materials::valid_texture_id(link),"Invalid material asset reference");
          if(!link.empty())result["materialAsset"]=link;
          return result;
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
    auto surfaces=std::make_shared<std::map<uint32_t,brush::Solid>>();
    std::map<std::string,brush::Solid> groups;
    for(const auto node:nodes) {
        const auto& e=entities_.at(node.id);
        const auto& spec=e.components.at("brush");
        auto local=generate_brush(spec);
        if(!brush::closed(local))throw std::invalid_argument("Brush source is not closed");
        for(size_t i=0;i<local.size();++i)local[i].sourceFace=static_cast<uint32_t>(i);
        auto placed=brush::transformed(local,e.matrix);
        for(auto& polygon:placed)polygon.owner=node.id;
        auto& group=groups[spec.at("group").get<std::string>()];
        const auto& kind=spec.at("operation");
        const auto operation=kind=="subtract"?brush::Operation::subtract:kind=="intersect"?brush::Operation::intersect:brush::Operation::unite;
        group=brush::combine(group,placed,operation);
    }
    auto mesh=std::make_shared<brush::Mesh>();
    auto batches=std::make_shared<std::vector<SurfaceBatch>>();
    // Only opt-in scenes use material batches. Legacy gallery/Brush Workshop
    // keep their original single gray draw, geometry and render path.
    std::map<std::pair<uint32_t,uint32_t>,Json> overrides;
    for(const auto node:nodes)for(const auto& item:entities_.at(node.id).components.at("brush").value("surfaces",Json::array()))
        overrides.emplace(std::pair{node.id,item.at("face").get<uint32_t>()},item.at("surface"));
    std::map<std::tuple<std::array<float,5>,std::string,std::string,uint64_t>,size_t> byMaterial;
    for(auto& [_,solid]:groups) {
        std::vector<brush::FaceSpan> spans;
        const auto part=brush::tessellate(solid,overrides.empty()?nullptr:&spans);
        const auto offset=static_cast<uint32_t>(mesh->vertices.size());
        check(mesh->vertices.size()+part.vertices.size()<=200000,"World brush mesh exceeds vertex budget");
        mesh->vertices.insert(mesh->vertices.end(),part.vertices.begin(),part.vertices.end());
        for(const auto index:part.indices)mesh->indices.push_back(index+offset);
        if(!overrides.empty())for(size_t f=0;f<solid.size();++f){
            const auto& polygon=solid[f];const auto span=spans.at(f);
            const auto found=overrides.find({polygon.owner,polygon.sourceFace});
            uint32_t preset=0;std::array<float,4> tint{.65f,.68f,.72f,1};
            std::array<float,2> repeat{1,1},shift{0,0};float angle=0;std::string texture,materialAsset;
            if(found!=overrides.end()){
                const auto& value=found->second;const auto name=value.at("preset").get<std::string>();
                constexpr std::array<std::string_view,6> names{"none","concrete","brick","steel","asphalt","tile"};
                preset=static_cast<uint32_t>(std::ranges::find(names,name)-names.begin());
                const auto rgb=value.at("tint").get<std::array<float,3>>();std::copy(rgb.begin(),rgb.end(),tint.begin());
                repeat=value.at("repeat").get<std::array<float,2>>();shift=value.at("offset").get<std::array<float,2>>();
                angle=DegreesToRadians(value.at("rotation").get<float>());texture=value.value("texture",std::string{});materialAsset=value.value("materialAsset",std::string{});
            }
            // Preserve linked brush ownership so blended faces from separate
            // objects can be ordered independently by the renderer.
            const std::tuple surfaceKey{std::array<float,5>{static_cast<float>(preset),tint[0],tint[1],tint[2],tint[3]},texture,materialAsset,
                materialAsset.empty()?uint64_t{0}:polygon.owner};
            auto [it,inserted]=byMaterial.try_emplace(surfaceKey,batches->size());
            if(inserted){check(batches->size()<512,"Brush surface material batch budget exceeded");batches->push_back({{},preset,tint,texture,materialAsset});}
            auto& batch=batches->at(it->second).mesh;
            const auto base=static_cast<uint32_t>(batch.vertices.size());
            const auto cs=std::cos(angle),sn=std::sin(angle);
            for(uint32_t i=0;i<span.vertexCount;++i){
                auto vertex=part.vertices.at(span.firstVertex+i);
                const auto u=vertex.uv[0]*repeat[0],v=vertex.uv[1]*repeat[1];
                vertex.uv[0]=cs*u-sn*v+shift[0];vertex.uv[1]=sn*u+cs*v+shift[1];
                batch.vertices.push_back(vertex);
            }
            for(uint32_t i=0;i<span.indexCount;++i)batch.indices.push_back(base+part.indices.at(span.firstIndex+i)-span.firstVertex);
        }
        for(auto& polygon:solid)(*surfaces)[polygon.owner].push_back(std::move(polygon));
    }
    ++meshVersion_;
    generated_=std::move(mesh);
    surfaceBatches_=std::move(batches);
    brushSurfaces_=std::move(surfaces);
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
StratumResult World::brush_surface_batches(StratumBrushSurfaceReply cb,void* context){
    if(!cb)return STRATUM_INVALID;
    if(id_.empty())return STRATUM_NOT_FOUND;
    update();std::vector<StratumBrushSurfaceBatch> views;
    if(surfaceBatches_)for(const auto& b:*surfaceBatches_){
        StratumBrushSurfaceBatch view{b.mesh.vertices.data(),b.mesh.indices.data(),static_cast<uint32_t>(b.mesh.vertices.size()),
            static_cast<uint32_t>(b.mesh.indices.size()),sizeof(brush::Vertex),b.material,{}};
        std::ranges::copy(b.tint,view.tint);views.push_back(view);
    }
    return cb(context,(uint64_t{epoch_}<<32)|meshVersion_,gridStep_,views.data(),static_cast<uint32_t>(views.size()));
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
            {"textured",e.components.contains("mesh")&&(e.components.at("mesh").value("previewMaterial",std::string("none"))!="none"||!e.components.at("mesh").value("texture",std::string{}).empty())},{"grid",false}});
    }
    return {{"id",id_},{"name",name_},{"generation",epoch_},{"revision",revision_},{"dirty",dirty_},{"undo",!undo_.empty()},{"redo",!redo_.empty()},{"entities",std::move(items)}};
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
            // Apply one inspector axis against the current native state, not a
            // stale React snapshot of the other two axes.
            auto patch=args;
            if(args.contains("axisEdit")) {
                const auto& change=args.at("axisEdit");
                const auto field=change.at("field").get<std::string>();
                const auto index=integer(change.at("index"),2);
                check(field=="position"||field=="euler"||field=="scale","Unknown transform axis field");
                check(!args.contains("position")&&!args.contains("rotation")&&!args.contains("scale")&&!args.contains("euler"),"Ambiguous transform edit");
                Json values;
                if(field=="euler") {
                    const auto angles=TryToEuler(e.local.orientation);
                    check(angles.has_value(),"Invalid current orientation");
                    values=Json::array({RadiansToDegrees(angles->roll),RadiansToDegrees(angles->pitch),RadiansToDegrees(angles->yaw)});
                } else values=requested.at(field);
                values.at(index)=change.at("value");
                patch[field]=std::move(values);
                if(field!="euler")requested[field]=patch.at(field);
            }
            if(patch.contains("euler")) {
                const auto a=vector<3>(patch.at("euler"),-36000,36000);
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
        } else if(command=="brushSurface") {
            check(e.components.contains("brush"),"Entity has no Brush");
            auto data=e.components.at("brush");
            auto entries=data.value("surfaces",Json::array());
            if(args.value("resetAll",false))entries=Json::array();
            else {
                const auto shape=generate_brush(data);
                const auto face=integer(args.at("face"),4095);
                check(face<shape.size(),"Invalid source face index");
                auto found=std::ranges::find_if(entries,[&](const Json& x){return x.at("face")==face;});
                if(found!=entries.end())entries.erase(found);
                if(!args.value("reset",false))entries.push_back({{"face",face},{"surface",validate_surface(args.at("surface"))}});
            }
            data["surfaces"]=std::move(entries);e.components["brush"]=validate_brush(data);
        } else if(command=="brushEdit") {
            check(e.components.contains("brush"),"Entity has no Brush");
            auto data=e.components.at("brush");
            check(!data.contains("surfaces"),"Reset surface overrides before changing brush topology");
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
                        check(data.contains(field)||(key=="mesh"&&(field=="texture"||field=="materialAsset")),"Unknown component property");
                        if(key=="brush"&&(field=="primitive"||field=="size"||field=="segments"||field=="edits"))
                            check(!data.contains("surfaces")||data.at(field)==value,"Reset surface overrides before changing brush topology");
                        if(key=="brush")check(field!="surfaces","Use brushSurface to edit surface overrides");
                        data[field]=value;
                    }
                    if(key=="mesh"&&changes.contains("previewMaterial")&&!changes.contains("texture"))data.erase("texture");
                    if(key=="mesh"&&!changes.contains("materialAsset")&&(changes.contains("previewMaterial")||changes.contains("tint")||changes.contains("texture")))data.erase("materialAsset");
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
    if(command=="materialDropTarget") {
        if(id_.empty()||gesture_)return false;
        try {
            const auto id=resolve(args.at("id"));update();const auto& e=entities_.at(id);
            return e.enabled&&e.components.contains("mesh")&&(!e.components.contains("visibility")||e.components.at("visibility").at("visible").get<bool>());
        }catch(const std::exception&){return false;}
    }
    if(command=="materialPreview") {
        if(args.empty()){const bool changed=materialPreview_.has_value();materialPreview_.reset();return {{"accepted",false},{"changed",changed}};}
        // Reuse the mesh descriptor validation rules; no editing transaction.
        const auto preset=args.at("preset").get<std::string>();
        check(preset=="none"||preset=="concrete"||preset=="brick"||preset=="steel"||preset=="asphalt"||preset=="tile","Unknown preview material");
        const auto tint=vector<4>(args.at("tint"),0,1);
        const auto texture=args.value("texture",std::string{});
        check(materials::valid_texture_id(texture)&&(texture.empty()||preset=="none"),"Invalid preview texture reference");
        uint64_t target{};
        if(!id_.empty()&&!gesture_){
            try {
                const auto id=resolve(args.at("id"));update();const auto& e=entities_.at(id);
                if(e.enabled&&e.components.contains("mesh")&&
                   (!e.components.contains("visibility")||e.components.at("visibility").at("visible").get<bool>()))target=handle(id);
            }catch(const std::exception&) { /* stale or non-renderable target */ }
        }
        const bool changed=target?(!materialPreview_||materialPreview_->entity!=target||materialPreview_->preset!=preset||materialPreview_->tint!=tint||materialPreview_->texture!=texture):materialPreview_.has_value();
        if(target)materialPreview_=MaterialPreview{target,preset,tint,texture};else materialPreview_.reset();
        return {{"accepted",target!=0},{"changed",changed}};
    }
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
        const auto value=integer(args.at("step"),5000);
        constexpr std::array steps{1u,5u,10u,25u,50u,100u,250u,500u,1000u,2500u,5000u};
        check(std::ranges::find(steps,value)!=steps.end(),"Unsupported grid interval");
        gridStep_=static_cast<float>(value);
        return true;
    }
    if(command=="focusBounds") {
        const auto& ids=args.at("ids");
        check(ids.is_array()&&ids.size()<=entityLimit,"Invalid focus selection");
        update();
        std::map<uint32_t,bool> included;
        for(const auto& id:ids)included[resolve(id)]=true;
        Vec3 lo{},hi{};bool valid=false;
        const auto point=[&](Vec3 v){
            if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return;
            if(!valid){lo=hi=v;valid=true;return;}
            lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
            hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
        };
        for(const auto id:order_) {
            const auto& e=entities_.at(id);
            // A selected parent frames its subtree, without double-counting a
            // child that was also selected. Include hidden editable source solids.
            if(!included.contains(id)&&(!e.parent||!included.contains(e.parent)))continue;
            included[id]=true;
            const auto local=[&](Vec3 v){if(const auto q=TryTransformPointAffine(e.matrix,v))point(*q);};
            if(e.components.contains("brush")) {
                const auto shape=generate_brush(e.components.at("brush"));
                for(const auto v:brush::points(shape))if(const auto q=TryToFloat(v))local(*q);
            }
            if(e.components.contains("mesh")) {
                const auto& kind=e.components.at("mesh").at("primitive");
                if(kind=="sphere") {
                    // Exact AABB of the transformed radius-50 sphere (conservative
                    // for the tessellated surface), including nonuniform scaling.
                    const Vec3 c{e.matrix(0,3),e.matrix(1,3),e.matrix(2,3)};
                    const Vec3 r{50*std::hypot(e.matrix(0,0),e.matrix(0,1),e.matrix(0,2)),
                                 50*std::hypot(e.matrix(1,0),e.matrix(1,1),e.matrix(1,2)),
                                 50*std::hypot(e.matrix(2,0),e.matrix(2,1),e.matrix(2,2))};
                    point(c-r);point(c+r);
                } else {
                    const bool plane=kind=="plane";const float r=plane?500.f:50.f;
                    for(unsigned i=0;i<(plane?4u:8u);++i)local({i&1?r:-r,i&2?r:-r,plane?-.4f:(i&4?r:-r)});
                }
            }
            // Empty entities and cameras have no mesh. Their pivot participates.
            if(!e.components.contains("brush")&&!e.components.contains("mesh"))local({});
        }
        if(!valid)return nullptr;
        return {{"min",vec(lo)},{"max",vec(hi)}};
    }
    if(command=="brushInfo") {
        const auto& e=entities_.at(resolve(args.at("id")));
        check(e.components.contains("brush"),"Entity has no Brush");
        const auto solid=generate_brush(e.components.at("brush"));
        const auto box=brush::bounds(solid);
        return {{"faces",solid.size()},{"edges",brush::edges(solid).size()},{"vertices",brush::points(solid).size()},
                {"bounds",{{"min",{box.min.x,box.min.y,box.min.z}},{"max",{box.max.x,box.max.y,box.max.z}}}}};
    }
    if(command=="pick"||command=="place"||command=="gizmo"||command=="brushPick"||command=="brushOutline"||command=="selectionOutline"||command=="selectionOutlines"||command=="rectangleSelect")return view_action(command,args);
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
// Native HWND targets are no longer limited to the diagnostic readback budget.
constexpr float editorMaxDimension=4096.f;
struct EditorView {
    Mat4 vp;
    Viewport pixels;
    Vec3 eye,outward;
    float worldPerPixel;
    bool orthographic;
};
EditorView editor_view(const Json& frame,Vec3 origin) {
    const auto& camera=frame.at("camera");
    const auto& flags=frame.at("viewport");
    const auto eye=to_vec(camera.at("eye"),100000);
    const auto target=to_vec(camera.at("target"),100000);
    const auto up=to_vec(flags.at("up"),1);
    const float w=scalar(frame.at("width"),16,editorMaxDimension),h=scalar(frame.at("height"),16,editorMaxDimension);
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
            2*(ortho?half:std::max(5.0f,depth)*std::tan(fov*0.5f))/h,ortho};
}
struct AxisProjection {
    Vec3 direction;
    Vec2 from,to;
    float units;
    bool visible;
    std::vector<std::array<float,2>> ring;
};
AxisProjection editor_axis(const EditorView& view,const Mat4& matrix,size_t index,bool local,float displayScale=1.f) {
    const Vec3 worldAxes[]{Forward,Left,Up};
    const auto direction=local?TryNormalize(TransformDirection(matrix,worldAxes[index])):std::optional{worldAxes[index]};
    check(direction.has_value(),"Degenerate local axis");
    const auto center=position(matrix);
    const auto start=TryProject(center,view.vp,view.pixels);
    const float units=view.worldPerPixel*66*displayScale;
    const auto end=TryProject(center+units * *direction,view.vp,view.pixels);
    if(!start||!end||start->pixelDepth.z<0||start->pixelDepth.z>1) return {*direction,{},{},units,false,{}};
    const Vec2 from{start->pixelDepth.x,start->pixelDepth.y};
    Vec2 to{end->pixelDepth.x,end->pixelDepth.y};
    std::vector<std::array<float,2>> ring;
    return {*direction,from,to,units,LengthSquared(to-from)>36,std::move(ring)};
}

// Translate handles 0..2 are axes, 3..5 are XY, XZ, YZ. All positions
// are measured on a plane fixed at gesture start, not a screen-space slope.
constexpr std::array<std::array<size_t,2>,3> translatePairs{{{0,1},{0,2},{1,2}}};
struct TranslateHandle {
    Vec3 a,b,normal,center;
    std::array<Vec2,4> polygon{};
    bool visible=false;
};
TranslateHandle translate_handle(const EditorView& view,const Mat4& matrix,size_t index,bool local,float scale) {
    TranslateHandle result{};result.center=position(matrix);
    const auto facing=TryNormalize(view.orthographic?view.outward:view.eye-result.center);
    if(!facing)return result;
    const auto a=editor_axis(view,matrix,index<3?index:translatePairs[index-3][0],local,scale);
    result.a=a.direction;
    if(index<3){
        const auto n=TryNormalize(*facing-Dot(*facing,result.a)*result.a);
        if(!a.visible||!n||std::abs(Dot(*n,*facing))<.12f)return result;
        result.normal=*n;result.visible=true;return result;
    }
    const auto b=editor_axis(view,matrix,translatePairs[index-3][1],local,scale);
    result.b=b.direction;
    const auto n=TryNormalize(Cross(result.a,result.b));
    if(!a.visible||!b.visible||!n||std::abs(Dot(*n,*facing))<.18f)return result;
    result.normal=*n;
    constexpr std::array<Vec2,4> corners{{{.27f,.27f},{.49f,.27f},{.49f,.49f},{.27f,.49f}}};
    for(size_t i=0;i<4;++i){
        const auto p=TryProject(result.center+a.units*corners[i].x*result.a+b.units*corners[i].y*result.b,view.vp,view.pixels);
        if(!p||p->pixelDepth.z<0||p->pixelDepth.z>1)return result;
        result.polygon[i]={p->pixelDepth.x,p->pixelDepth.y};
    }
    float twiceArea=0;
    for(size_t i=0;i<4;++i){const auto u=result.polygon[i]-result.polygon[0],v=result.polygon[(i+1)%4]-result.polygon[0];twiceArea+=u.x*v.y-u.y*v.x;}
    result.visible=std::abs(twiceArea)>48*scale*scale;return result;
}
std::optional<Vec3> translate_point(const EditorView& view,const TranslateHandle& handle,Vec2 pixel){
    const auto ray=TryScreenRay(pixel,view.vp,view.pixels);
    if(!ray)return std::nullopt;
    const auto d=Dot(ray->direction,handle.normal);
    if(std::abs(d)<.035f)return std::nullopt;
    const auto t=Dot(handle.center-ray->origin,handle.normal)/d;
    if(!std::isfinite(t)||t<0||t>100000.f)return std::nullopt;
    return ray->origin+t*ray->direction;
}
float gizmo_display_scale(const Json& args){return args.contains("displayScale")?scalar(args.at("displayScale"),.125f,4.f):1.f;}

// Rotation is evaluated in world space or the parent's coordinate system.
// In local mode the ring is the projection of an unscaled local circle
// through the parent affine transform, not the scaled object mesh.
struct RotationHandle {
    Mat4 toWorld=Mat4::Identity(),toGesture=Mat4::Identity();
    Vec3 center{},normal{},a{},b{};
    Vec2 from{};
    std::vector<std::array<float,2>> ring;
    bool visible=false;
};
RotationHandle rotation_handle(const EditorView& view,const Transform& local,const Mat4& parent,
                               const Mat4& matrix,size_t axis,bool localSpace,float scale,bool projectRing=true){
    RotationHandle h;
    const Vec3 unitAxes[]{Forward,Left,Up};
    h.center=localSpace?local.position:position(matrix);
    h.toWorld=localSpace?parent:Mat4::Identity();
    if(!TryInverseAffine(h.toWorld,h.toGesture))return h;
    h.normal=localSpace?RotateUnit(local.orientation,unitAxes[axis]):unitAxes[axis];
    h.a=localSpace?RotateUnit(local.orientation,unitAxes[(axis+1)%3]):unitAxes[(axis+1)%3];
    h.b=Cross(h.normal,h.a);
    const auto center=TransformPointAffine(h.toWorld,h.center);
    const auto a=TransformDirection(h.toWorld,h.a),b=TransformDirection(h.toWorld,h.b);
    const auto n=TryNormalize(Cross(a,b));
    const auto facing=TryNormalize(view.orthographic?view.outward:view.eye-center);
    const auto projected=TryProject(center,view.vp,view.pixels);
    if(!n||!facing||!projected||projected->pixelDepth.z<0||projected->pixelDepth.z>1||std::abs(Dot(*n,*facing))<.16f)return h;
    h.from={projected->pixelDepth.x,projected->pixelDepth.y};
    const float length=std::max(Length(a),Length(b));
    if(!std::isfinite(length)||length<1e-6f)return h;
    const float radius=view.worldPerPixel*75*scale/length;
    if(!projectRing){h.visible=true;return h;}
    constexpr int segments=96;
    for(int i=0;i<=segments;++i){
        const float t=Tau<float>*i/segments;
        const auto p=TryProject(center+radius*(std::cos(t)*a+std::sin(t)*b),view.vp,view.pixels);
        if(!p||p->pixelDepth.z<0||p->pixelDepth.z>1){h.ring.clear();return h;}
        h.ring.push_back({p->pixelDepth.x,p->pixelDepth.y});
    }
    h.visible=true;return h;
}
std::optional<Vec3> rotation_radial(const EditorView& view,const RotationHandle& h,Vec2 pixel,float scale){
    if(!h.visible||LengthSquared(pixel-h.from)<16*scale*scale)return std::nullopt;
    const auto ray=TryScreenRay(pixel,view.vp,view.pixels);
    if(!ray)return std::nullopt;
    const auto origin=TransformPointAffine(h.toGesture,ray->origin);
    const auto direction=TryNormalize(TransformDirection(h.toGesture,ray->direction));
    if(!direction)return std::nullopt;
    const float d=Dot(*direction,h.normal);
    if(std::abs(d)<.035f)return std::nullopt;
    const float t=Dot(h.center-origin,h.normal)/d;
    if(!std::isfinite(t)||t<0||t>1e8f)return std::nullopt;
    const auto offset=origin+t* *direction-h.center;
    return TryNormalize(offset-Dot(offset,h.normal)*h.normal);
}
// Preserve position and every signed scale component. A world rotation of a
// child below a nonuniform parent may require shear: reject that sample.
std::optional<Quaternion> rotation_orientation(const Transform& initial,const Mat4& parent,
                                                const RotationHandle& h,size_t axis,bool localSpace,float degrees){
    const float wrapped=std::remainder(degrees,360.f);
    if(std::abs(wrapped)<.001f)return initial.orientation;
    const Vec3 unitAxes[]{Forward,Left,Up};
    const auto q=TryAxisAngle(localSpace?unitAxes[axis]:h.normal,DegreesToRadians(wrapped));
    if(!q)return std::nullopt;
    if(localSpace)return TryNormalize(initial.orientation* *q);
    Mat4 inverse;
    if(!TryInverseAffine(parent,inverse))return std::nullopt;
    const auto delta=LinearPart(inverse)* *TryToMatrix(*q)*LinearPart(parent);
    return TryFromMatrix(delta* *TryToMatrix(initial.orientation));
}

}

Json World::view_action(std::string_view command,const Json& args) {
    const auto renderable=[](const Entity& e){return e.enabled&&(e.components.contains("mesh")||e.components.contains("brush"))&&
        (!e.components.contains("visibility")||e.components.at("visibility").at("visible").get<bool>());};
    // Project real RenderDemo triangles and evaluated CSG surfaces. Mirrored
    // transforms preserve exterior winding, as in the OpenGL renderer.
    const auto projected=[&](uint32_t id,const Entity& e,const EditorView& view,auto&& consume,size_t& work)->bool {
        using namespace selection;
        constexpr size_t maxWork=300000;
        const auto emit=[&](const std::array<Clip,3>& points){
            if(++work>maxWork)return false;
            auto polygon=project(points,view.pixels.width,view.pixels.height);
            if(!polygon.empty())consume(polygon);
            return true;
        };
        if(e.components.contains("mesh")){
            const auto& mesh=primitive(e.components.at("mesh").at("primitive").get<std::string>());
            const auto vp=view.vp*e.matrix;
            const bool floor=e.components.at("mesh").at("primitive")=="plane";
            const float extent=floor?500.f:50.f;
            std::array<Clip,8> corners{};
            for(unsigned i=0;i<8;++i)corners[i]=clipPoint(vp,{i&1?extent:-extent,i&2?extent:-extent,floor?-.4f:(i&4?extent:-extent)});
            bool outside=false;for(unsigned side=0;side<6;++side)if(std::ranges::all_of(corners,[&](const auto& c){return plane(c,side)<0;})){outside=true;break;}
            if(!outside){
                std::vector<Clip> points;points.reserve(mesh.vertices.size());for(const auto& vertex:mesh.vertices)points.push_back(clipPoint(vp,vertex.position));
                const bool mirror=Determinant(LinearPart(e.matrix))<0;
                for(size_t i=0;i<mesh.indices.size();i+=3)if(!emit({points[mesh.indices[i]],points[mesh.indices[i+(mirror?2:1)]],points[mesh.indices[i+(mirror?1:2)]]}))return false;
            }
        }
        if(brushSurfaces_){
            const auto it=brushSurfaces_->find(id);
            if(it!=brushSurfaces_->end())for(const auto& face:it->second){
                std::vector<Clip> points;points.reserve(face.points.size());
                for(const auto& point:face.points){const auto p=TryToFloat(point);if(!p){points.clear();break;}points.push_back(clipPoint(view.vp,*p));}
                for(size_t i=1;i+1<points.size();++i)if(!emit({points[0],points[i],points[i+1]}))return false;
            }
        }
        return true;
    };
    if(command=="rectangleSelect") {
        const auto view=editor_view(args.at("view"),{});
        const auto bounds=vector<4>(args.at("box"),0,editorMaxDimension);
        check(bounds[0]<=bounds[2]&&bounds[1]<=bounds[3]&&bounds[2]<=view.pixels.width&&bounds[3]<=view.pixels.height,"Invalid selection rectangle");
        const auto mode=args.value("mode",std::string("center"));
        check(mode=="center"||mode=="contain"||mode=="touch","Unknown rectangle selection mode");
        Json selected=Json::array();size_t work=0;
        const auto inside=[&](double x,double y){return x>=bounds[0]&&y>=bounds[1]&&x<=bounds[2]&&y<=bounds[3];};
        for(const auto& [id,entity]:entities_) {
            if(!renderable(entity))continue;
            if(!entity.components.contains("mesh")&&(!brushSurfaces_||!brushSurfaces_->contains(id)))continue;
            if(mode=="center"){
                const auto p=TryProject(position(entity.matrix),view.vp,view.pixels);
                if(p&&p->insideClip&&inside(p->pixelDepth.x,p->pixelDepth.y))selected.push_back(handle(id));
                continue;
            }
            bool any=false,all=true,touch=false;
            if(!projected(id,entity,view,[&](const auto& polygon){
                any=true;
                for(const auto p:polygon)all=all&&inside(p.x,p.y);
                for(size_t i=1;!touch&&i+1<polygon.size();++i)touch=selection::touches(selection::triangle(polygon[0],polygon[i],polygon[i+1]),bounds[0],bounds[1],bounds[2],bounds[3]);
            },work))throw std::invalid_argument("Rectangle selection geometry budget exceeded");
            if(any&&(mode=="contain"?all:touch))selected.push_back(handle(id));
        }
        return selected;
    }
    if(command=="selectionOutline"||command=="selectionOutlines") {
        using namespace selection;
        const auto view=editor_view(args.at("view"),{});
        const bool single=command=="selectionOutline";
        const Json ids=single?Json::array({args.at("id")}):args.at("ids");
        check(ids.is_array()&&ids.size()<=entityLimit,"Invalid selection outline IDs");
        std::map<uint32_t,Edges> outlines;
        for(const auto& value:ids){
            try {const auto id=resolve(value);if(renderable(entities_.at(id)))outlines.try_emplace(id);}catch(const std::invalid_argument&){if(single)throw;}
        }
        Json result=Json::array();Occlusion occlusion(view.pixels.width,view.pixels.height);size_t work=0;
        if(!outlines.empty())for(const auto& [id,e]:entities_){
            if(!renderable(e))continue;
            const auto selected=outlines.find(id);
            if(!projected(id,e,view,[&](const auto& polygon){
                if(selected!=outlines.end())for(size_t i=0;i<polygon.size();++i)toggle(selected->second,polygon[i],polygon[(i+1)%polygon.size()]);
                for(size_t i=1;i+1<polygon.size();++i)occlusion.add(triangle(polygon[0],polygon[i],polygon[i+1]));
            },work)){occlusion.limit();break;}
            if(occlusion.limited())break;
        }
        size_t segments=0;
        if(!occlusion.limited())for(const auto& [id,edges]:outlines){
            Json lines=Json::array();
            for(const auto& [_,edge]:edges){
                constexpr double eps=1e-5;
                const auto border=[&](double a,double b,double v){return std::abs(a-v)<eps&&std::abs(b-v)<eps;};
                if(border(edge.a.x,edge.b.x,0)||border(edge.a.x,edge.b.x,view.pixels.width)||border(edge.a.y,edge.b.y,0)||border(edge.a.y,edge.b.y,view.pixels.height)||border(edge.a.z,edge.b.z,0)||border(edge.a.z,edge.b.z,1))continue;
                for(const auto& line:occlusion.visible(edge)){
                    if(++segments>6000){occlusion.limit();break;}
                    lines.push_back({{line.a.x,line.a.y},{line.b.x,line.b.y}});
                }
                if(occlusion.limited())break;
            }
            if(occlusion.limited())break;
            if(single)return lines;
            if(!lines.empty())result.push_back({{"id",handle(id)},{"edges",std::move(lines)}});
        }
        if(single)return Json::array();
        if(occlusion.limited())result.clear();
        return {{"outlines",std::move(result)},{"limited",occlusion.limited()}};
    }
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
        const auto xy=vector<2>(args.at("pixel"),0,editorMaxDimension);
        check(xy[0]<=view.pixels.width&&xy[1]<=view.pixels.height,"Pixel outside viewport");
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
        const auto p=vector<2>(args.at("pixel"),0,editorMaxDimension);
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
            const auto consider=[&](Vec3 point){
                const auto visible=TryProject(point,view.vp,view.pixels);
                const auto depth=Dot(point-ray->origin,ray->direction);
                if(visible&&visible->insideClip&&depth>=0&&depth<best){best=depth;picked=id;}
            };
            if(e.components.contains("mesh")){
                Mat4 inverse;
                if(!TryInverseAffine(e.matrix,inverse))continue;
                const auto origin=TryTransformPointAffine(inverse,ray->origin);
                const auto local=origin?TryRay(*origin,TransformDirection(inverse,ray->direction)):std::nullopt;
                if(!local)continue;
                const auto hit=selection::hitPrimitive(*local,e.components.at("mesh").at("primitive").get<std::string>());
                if(hit.status==QueryStatus::hit)if(const auto world=TryTransformPointAffine(e.matrix,hit.point))consider(*world);
            }
            if(brushSurfaces_) {
                const auto it=brushSurfaces_->find(id);
                if(it!=brushSurfaces_->end())for(const auto& polygon:it->second) {
                    const auto& polygonPoints=polygon.points;
                    for(size_t j=1;j+1<polygonPoints.size();++j) {
                        const auto a=TryToFloat(polygonPoints[0]),b=TryToFloat(polygonPoints[j]),c=TryToFloat(polygonPoints[j+1]);
                        if(!a||!b||!c)continue;
                        const auto hit=Intersect(*ray,Triangle{*a,*b,*c},FaceCull::back);
                        if(hit.status==QueryStatus::hit)consider(hit.point);
                    }
                }
            }
        }
        return handle(picked);
    }
    const auto& e=entities_.at(resolve(args.at("id")));
    const auto view=editor_view(args.at("view"),position(e.matrix));
    const auto local=args.value("space","world")=="local"||args.value("tool","translate")=="scale";
    const auto rotate=args.value("tool","translate")=="rotate";
    const bool translate=args.value("tool","translate")=="translate";
    const bool scaling=args.value("tool","translate")=="scale";
    const float scale=gizmo_display_scale(args);
    Json axes=Json::array(),planes=Json::array();
    for(size_t i=0;i<3;++i) {
        if(rotate){
            const auto h=rotation_handle(view,e.local,e.parent?entities_.at(e.parent).matrix:Mat4::Identity(),e.matrix,i,local,scale);
            if(h.visible)axes.push_back({{"axis",i},{"from",{h.from.x,h.from.y}},{"to",h.ring.front()},{"ring",h.ring}});
            continue;
        }
        const auto axis=editor_axis(view,e.matrix,i,local,scale);
        if(axis.visible&&(!(translate||scaling)||translate_handle(view,e.matrix,i,local,scale).visible))
            axes.push_back({{"axis",i},{"from",Json::array({axis.from.x,axis.from.y})},
                            {"to",Json::array({axis.to.x,axis.to.y})},{"ring",axis.ring}});
    }
    if(translate)for(size_t i=3;i<6;++i){
        const auto h=translate_handle(view,e.matrix,i,local,scale);
        if(h.visible){Json polygon=Json::array();for(auto p:h.polygon)polygon.push_back({p.x,p.y});planes.push_back({{"axis",i},{"points",std::move(polygon)}});}
    }
    Json uniform=nullptr;
    if(scaling){const auto p=TryProject(position(e.matrix),view.vp,view.pixels);if(p&&p->insideClip)uniform={p->pixelDepth.x,p->pixelDepth.y};}
    return {{"width",view.pixels.width},{"height",view.pixels.height},{"axes",std::move(axes)},{"planes",std::move(planes)},{"uniform",std::move(uniform)}};
}

Json World::gesture_action(std::string_view command,const Json& args) {
    if(command=="gizmoBegin") {
        check(!gesture_,"A transform is already in progress");
        const auto id=resolve(args.at("id"));
        const auto tool=args.at("tool").get<std::string>();
        check(tool=="translate"||tool=="rotate"||tool=="scale","Unknown transform tool");
        const auto axis=integer(args.at("axis"),tool=="translate"?5:tool=="scale"?3:2);
        std::set<uint32_t> members{id};
        if(args.contains("ids")){const auto& ids=args.at("ids");check(ids.is_array()&&ids.size()<=entityLimit,"Invalid transform selection");for(const auto& member:ids)members.insert(resolve(member));}
        std::vector<uint32_t> roots;
        for(const auto member:members){bool inherited=false;for(auto parent=entities_.at(member).parent;parent;parent=entities_.at(parent).parent)if(members.contains(parent)){inherited=true;break;}if(!inherited)roots.push_back(member);}
        const auto begin=[&](Vec3 radial={}){gesture_=Gesture{remember(),args,radial,0,0,roots,members.size()>1,1.f};};
        const auto& e=entities_.at(id);
        const auto view=editor_view(args.at("view"),position(e.matrix));
        const bool local=args.value("space","world")=="local"||tool=="scale";
        if(tool=="translate"||(tool=="scale"&&axis<3)){
            const auto handle=translate_handle(view,e.matrix,axis,local,gizmo_display_scale(args));
            const auto start=vector<2>(args.at("start"),0,editorMaxDimension);
            check(handle.visible&&translate_point(view,handle,{start[0],start[1]}).has_value(),"Translation handle is not accessible");
        }else if(tool=="rotate"){
            const float scale=gizmo_display_scale(args);
            const auto h=rotation_handle(view,e.local,e.parent?entities_.at(e.parent).matrix:Mat4::Identity(),e.matrix,axis,local,scale);
            const auto start=vector<2>(args.at("start"),0,editorMaxDimension);
            const auto radial=rotation_radial(view,h,{start[0],start[1]},scale);
            check(radial.has_value(),"Rotation ring is not accessible");
            begin(*radial);return true;
        }else {const auto p=TryProject(position(e.matrix),view.vp,view.pixels);check(p&&p->insideClip,"Uniform scale pivot is outside the viewport");(void)vector<2>(args.at("start"),0,editorMaxDimension);}
        begin();
        return true;
    }
    if(command=="gizmoCancel"&&!gesture_) return snapshot();
    check(gesture_.has_value(),"No active transform");
    if(command=="gizmoAngle")return gesture_->appliedDegrees;
    if(command=="gizmoFactor")return gesture_->appliedFactor;
    if(command=="gizmoCancel") {
        restore(gesture_->before);
        gesture_.reset();
        return snapshot();
    }
    if(command=="gizmoCommit") {
        if(std::ranges::any_of(gesture_->roots,[&](uint32_t id){return transform_json(entities_.at(id).local)!=transform_json(gesture_->before.entities->at(id).local);})) {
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
    const auto index=static_cast<size_t>(integer(options.at("axis"),tool=="translate"?5:tool=="scale"?3:2));
    const auto& initial=gesture_->before.entities->at(id);
    const bool localSpace=options.value("space","world")=="local"||tool=="scale";
    const auto view=editor_view(options.at("view"),position(initial.matrix));
    
    const auto delta=vector<2>(args.at("delta"),-16384,16384);
    const float step=options.contains("snap")?scalar(options.at("snap"),0,1000):0;
    const auto snapped=[&](float amount){return step>0?std::round(amount/step)*step:amount;};
    auto local=initial.local;
    Vec3 worldShift{};
    Mat4 groupDelta=Mat4::Identity();
    float appliedDegrees=gesture_->appliedDegrees,appliedFactor=gesture_->appliedFactor;
    const auto pivot=position(initial.matrix);
    if(tool=="translate"){
        const auto handle=translate_handle(view,initial.matrix,index,localSpace,gizmo_display_scale(options));
        const auto start=vector<2>(options.at("start"),0,editorMaxDimension);
        const auto a=translate_point(view,handle,{start[0],start[1]});
        const auto b=translate_point(view,handle,{start[0]+delta[0],start[1]+delta[1]});
        if(!a||!b)return false; // Keep last valid transform at a grazing/behind-camera ray.
        const auto diff=*b-*a;
        float u=Dot(diff,handle.a),v=0;
        if(index>=3){const float ab=Dot(handle.a,handle.b),bb=Dot(diff,handle.b),det=1-ab*ab;
            if(det<.001f)return false;
            v=(bb-ab*u)/det;u=(u-ab*bb)/det;
        }
        if(std::abs(u)>100000.f||std::abs(v)>100000.f)return false;
        auto shift=snapped(u)*handle.a+snapped(v)*handle.b;worldShift=shift;
        if(initial.parent){Mat4 inverse;if(!TryInverseAffine(gesture_->before.entities->at(initial.parent).matrix,inverse))return false;shift=TransformDirection(inverse,shift);}
        local.position=initial.local.position+shift;
        // Translation must preserve the original quaternion and signed scale,
        // including descendants of rotated non-uniformly scaled parents.
        if(!gesture_->group&&(!IsFinite(local.position)||std::abs(local.position.x)>1e6f||std::abs(local.position.y)>1e6f||std::abs(local.position.z)>1e6f))return false;
    } else if(tool=="rotate") {
        const auto parent=initial.parent?gesture_->before.entities->at(initial.parent).matrix:Mat4::Identity();
        const float scale=gizmo_display_scale(options);
        const auto h=rotation_handle(view,initial.local,parent,initial.matrix,index,localSpace,scale,false);
        const auto start=vector<2>(options.at("start"),0,editorMaxDimension);
        const auto radial=rotation_radial(view,h,{start[0]+delta[0],start[1]+delta[1]},scale);
        if(!radial)return false;
        const auto previous=gesture_->rotationRadial;
        const float increment=RadiansToDegrees(std::atan2(Dot(h.normal,Cross(previous,*radial)),Dot(previous,*radial)));
        gesture_->rotationRadial=*radial;
        gesture_->rotationDegrees=std::clamp(gesture_->rotationDegrees+increment,-36000.0,36000.0);
        const float degrees=snapped(static_cast<float>(gesture_->rotationDegrees));
        if(gesture_->group){
            const auto q=TryAxisAngle(h.normal,DegreesToRadians(std::remainder(degrees,360.f)));
            if(!q)return false;
            groupDelta=h.toWorld*FromLinear(*TryToMatrix(*q),{})*h.toGesture;
            groupDelta=FromLinear(LinearPart(groupDelta),{});
        }else{
            const auto q=rotation_orientation(initial.local,parent,h,index,localSpace,degrees);
            if(!q)return false;
            local.orientation=*q;
        }
        appliedDegrees=degrees;
    } else {
        const float display=gizmo_display_scale(options);
        float fraction=0;
        if(index==3){ // Uniform scale: drag right/up, independent of camera orientation.
            fraction=(delta[0]-delta[1])/(66.f*display);
        }else{
            const auto handle=translate_handle(view,initial.matrix,index,true,display);
            const auto start=vector<2>(options.at("start"),0,editorMaxDimension);
            const auto a=translate_point(view,handle,{start[0],start[1]});
            const auto b=translate_point(view,handle,{start[0]+delta[0],start[1]+delta[1]});
            if(!a||!b)return false;
            fraction=Dot(*b-*a,handle.a)/(view.worldPerPixel*66.f*display);
        }
        if(!std::isfinite(fraction))return false;
        const float factor=std::clamp(1+snapped(fraction),.01f,100.f);
        appliedFactor=factor;
        if(gesture_->group){
            auto stretch=Mat3::Identity();
            for(size_t i=0;i<3;++i)if(index==3||index==i)stretch(i,i)=factor;
            if(index==3)groupDelta=FromLinear(stretch,{});
            else {Mat4 inv;if(!TryInverseAffine(initial.matrix,inv))return false;groupDelta=FromLinear(LinearPart(initial.matrix)*stretch*LinearPart(inv),{});}
        }else for(size_t i=0;i<3;++i)if(index==3||index==i){
            const float value=initial.local.scale[i]*factor;
            if(!std::isfinite(value)||std::abs(value)<.001f||std::abs(value)>1000.f)return false;
            local.scale[i]=value;
        }
    }
    World candidate=*this;
    const auto valid=[](const Transform& t){return IsFinite(t.position)&&IsFinite(t.scale)&&
        std::abs(t.position.x)<=1e6f&&std::abs(t.position.y)<=1e6f&&std::abs(t.position.z)<=1e6f&&
        std::abs(t.scale.x)>=.001f&&std::abs(t.scale.y)>=.001f&&std::abs(t.scale.z)>=.001f&&
        std::abs(t.scale.x)<=1000.f&&std::abs(t.scale.y)<=1000.f&&std::abs(t.scale.z)<=1000.f;};
    if(!gesture_->group){if(!valid(local))return false;candidate.entities_.at(id).local=local;}
    else for(const auto member:gesture_->roots){
        const auto& source=gesture_->before.entities->at(member);
        auto next=source.local;
        const auto parent=source.parent?gesture_->before.entities->at(source.parent).matrix:Mat4::Identity();
        Mat4 inv;if(!TryInverseAffine(parent,inv))return false;
        if(tool=="translate")next.position=source.local.position+TransformDirection(inv,worldShift);
        else if((tool=="rotate"&&std::abs(std::remainder(appliedDegrees,360.f))<.001f)||(tool=="scale"&&appliedFactor==1.f)){}
        else if(tool=="scale"&&index==3){
            next.position=TransformPointAffine(inv,pivot+appliedFactor*(position(source.matrix)-pivot));
            next.scale=source.local.scale*appliedFactor;
        }else{
            const auto desired=inv*Translation(pivot)*groupDelta*Translation(-pivot)*source.matrix;
            next.position=position(desired);
            auto basis=LinearPart(desired);
            for(size_t i=0;i<3;++i){
                const float magnitude=Length(basis.Column(i));
                if(!std::isfinite(magnitude)||magnitude<.001f||magnitude>1000.f)return false;
                const float signedMagnitude=std::copysign(magnitude,source.local.scale[i]);
                if(tool=="rotate"&&std::abs(signedMagnitude-source.local.scale[i])>1e-4f*std::abs(source.local.scale[i]))return false;
                next.scale[i]=tool=="rotate"?source.local.scale[i]:signedMagnitude;
                for(size_t row=0;row<3;++row)basis(row,i)/=next.scale[i];
            }
            const auto q=TryFromMatrix(basis);if(!q)return false;next.orientation=*q;
        }
        if(!valid(next))return false;
        candidate.entities_.at(member).local=next;
    }
    candidate.transformsDirty_=true;
    try{candidate.update();}catch(const std::exception&){return false;}
    candidate.gesture_->appliedDegrees=appliedDegrees;
    candidate.gesture_->appliedFactor=appliedFactor;
    *this=std::move(candidate);
    return true;
}

StratumResult World::preview_material(uint64_t entity,uint32_t* out) const {
    if(!out)return STRATUM_INVALID;
    if(id_.empty())return STRATUM_NOT_FOUND;
    const auto id=static_cast<uint32_t>(entity&idLimit);
    const auto it=entities_.find(id);
    if((entity>>28)!=epoch_||it==entities_.end()||!it->second.components.contains("mesh"))return STRATUM_NOT_FOUND;
    const auto material=materialPreview_&&materialPreview_->entity==entity?materialPreview_->preset:it->second.components.at("mesh").value("previewMaterial",std::string("none"));
    constexpr std::array<std::string_view,STRATUM_PREVIEW_COUNT> names{"none","concrete","brick","steel","asphalt","tile"};
    const auto found=std::find(names.begin(),names.end(),material);
    if(found==names.end())return STRATUM_INVALID;
    *out=static_cast<uint32_t>(found-names.begin());return STRATUM_OK;
}
namespace {
StratumResult copy_texture_id(const std::string& id,char* out,uint32_t capacity){
    if(!out||capacity<=id.size())return STRATUM_INVALID;
    std::copy(id.begin(),id.end(),out);out[id.size()]='\0';return STRATUM_OK;
}
}
StratumResult World::mesh_material_link(uint64_t entity,char* out,uint32_t capacity) const {
    const auto it=entities_.find(static_cast<uint32_t>(entity&idLimit));
    if(id_.empty()||(entity>>28)!=epoch_||it==entities_.end()||!it->second.components.contains("mesh"))return STRATUM_NOT_FOUND;
    return copy_texture_id(materialPreview_&&materialPreview_->entity==entity?std::string{}:it->second.components.at("mesh").value("materialAsset",std::string{}),out,capacity);
}
StratumResult World::surface_material_link(uint64_t serial,uint32_t index,char* out,uint32_t capacity){
    if(id_.empty())return STRATUM_NOT_FOUND;
    update();if(serial!=((uint64_t{epoch_}<<32)|meshVersion_)||!surfaceBatches_||index>=surfaceBatches_->size())return STRATUM_NOT_FOUND;
    return copy_texture_id(surfaceBatches_->at(index).materialAsset,out,capacity);
}
StratumResult World::mesh_texture(uint64_t entity,char* out,uint32_t capacity) const {
    if(id_.empty())return STRATUM_NOT_FOUND;
    const auto it=entities_.find(static_cast<uint32_t>(entity&idLimit));
    if((entity>>28)!=epoch_||it==entities_.end()||!it->second.components.contains("mesh"))return STRATUM_NOT_FOUND;
    return copy_texture_id(materialPreview_&&materialPreview_->entity==entity?materialPreview_->texture:it->second.components.at("mesh").value("texture",std::string{}),out,capacity);
}
StratumResult World::surface_texture(uint64_t serial,uint32_t index,char* out,uint32_t capacity){
    if(id_.empty())return STRATUM_NOT_FOUND;
    update();if(serial!=((uint64_t{epoch_}<<32)|meshVersion_)||!surfaceBatches_||index>=surfaceBatches_->size())return STRATUM_NOT_FOUND;
    return copy_texture_id(surfaceBatches_->at(index).texture,out,capacity);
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
        const auto tint=materialPreview_&&materialPreview_->entity==draw.entity?materialPreview_->tint:mesh.at("tint").get<std::array<float,4>>();
        std::ranges::copy(tint,draw.tint);
        if(const auto result=visitor(payload,&draw);result!=STRATUM_OK) return result;
    }
    return STRATUM_OK;
}
}
