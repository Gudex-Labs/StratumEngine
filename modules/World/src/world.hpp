#pragma once

#include <stratum/math/math.hpp>
#include <stratum/world.h>
#include <stratum/world_brush.h>
#include <stratum/brush.hpp>
#include <json.hpp>

#include <map>
#include <deque>
#include <memory>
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
    StratumResult brush_mesh(StratumWorldBrushReply,void*);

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
    };
    Entities entities_;
    std::shared_ptr<const std::map<uint32_t,brush::Solid>> brushSources_;
    std::shared_ptr<const brush::Mesh> generated_;
    std::string brushKey_;
    uint32_t meshVersion_{};
    float gridStep_=50;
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
