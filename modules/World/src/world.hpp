#pragma once

#include <stratum/math/math.hpp>
#include <stratum/world.h>
#include <stratum/world_brush.h>
#include <stratum/world_brush_surface.h>
#include <stratum/world_texture.h>
#include <stratum/brush.hpp>
#include <json.hpp>

#include <array>
#include <map>
#include <deque>
#include <memory>
#include <optional>
#include <limits>
#include <string_view>
#include <vector>

namespace stratum::world {
using Json = nlohmann::json;
namespace math = stratum::math;

class World {
public:
    Json request(std::string_view command,const Json& args);
    StratumResult visit(StratumWorldVisitor,void*);
    StratumResult preview_material(uint64_t entity,uint32_t* out) const;
    StratumResult mesh_material_link(uint64_t,char*,uint32_t) const;
    StratumResult surface_material_link(uint64_t,uint32_t,char*,uint32_t);
    StratumResult mesh_texture(uint64_t,char*,uint32_t) const;
    StratumResult surface_texture(uint64_t,uint32_t,char*,uint32_t);
    StratumResult brush_mesh(StratumWorldBrushReply,void*);
    StratumResult brush_surface_batches(StratumBrushSurfaceReply,void*);

private:
    struct Entity {
        std::string name;
        uint32_t parent{};
        bool active{true};
        math::Transform local;
        Json components=Json::object();
        math::Mat4 matrix=math::Mat4::Identity();
        bool enabled{true};
    };
    using Entities=std::map<uint32_t,Entity>;
    static constexpr size_t entityLimit=2048;
    static constexpr uint32_t idLimit=0xfffffff;
    struct Snapshot {
        std::shared_ptr<const Entities> entities;
        uint64_t tag{};
    };
    struct Gesture {
        Snapshot before;
        Json settings;
        math::Vec3 rotationRadial{};
        double rotationDegrees{};
        float appliedDegrees{};
        std::vector<uint32_t> roots;
        bool group=false;
        float appliedFactor=1.f;
    };
    Entities entities_;
    // Editor-only drag preview: never part of Entities, Snapshot or serialization.
    struct MaterialPreview { uint64_t entity{}; std::string preset; std::array<float,4> tint{}; std::string texture; };
    std::optional<MaterialPreview> materialPreview_;
    std::shared_ptr<const std::map<uint32_t,brush::Solid>> brushSurfaces_;
    std::shared_ptr<const brush::Mesh> generated_;
    struct SurfaceBatch {brush::Mesh mesh;uint32_t material{};std::array<float,4> tint{};std::string texture,materialAsset;};
    std::shared_ptr<const std::vector<SurfaceBatch>> surfaceBatches_;
    std::string brushKey_;
    uint32_t meshVersion_{};
    float gridStep_=1;
    std::deque<Snapshot> undo_,redo_;
    std::optional<Gesture> gesture_;
    std::vector<uint32_t> order_;
    std::string id_,name_,project_;
    uint32_t epoch_{}, next_{1};
    uint64_t revision_{}, tag_{}, savedTag_{std::numeric_limits<uint64_t>::max()};
    bool dirty_{}, transformsDirty_{};

    void require_open() const;
    void update();
    void rebuild_brushes();
    void replace(std::string project,std::string id,std::string name,Entities entities,uint32_t next,bool saved);
    uint64_t handle(uint32_t id) const noexcept;
    uint32_t resolve(const Json&, bool root=false) const;
    Json snapshot();
    Json serialize() const;
    uint32_t mutate(std::string_view command,const Json& args);
    Snapshot remember() const;
    void restore(const Snapshot&);
    void push(std::deque<Snapshot>&,Snapshot);
    Json view_action(std::string_view command,const Json& args);
    Json gesture_action(std::string_view command,const Json& args);
};
}
