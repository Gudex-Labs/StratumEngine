#include <stratum/material_asset.hpp>
#include <iostream>
#include <limits>
using namespace stratum::materials;
void check(bool condition) { if (!condition) throw std::runtime_error("Material test assertion failed"); }
template<class F> void rejects(F fn) { bool rejected=false; try { fn(); } catch (const std::exception&) { rejected=true; } check(rejected); }
int main() {
    try {
        for(auto preset : presets) {
            Json props={{"preset",std::string(preset)},{"tint",{0.0,.5,1.0}}};
            check(parse(document(props))==props);
        }
        Json good={{"preset","brick"},{"tint",{0.0,.5,1.0}}};
        auto invalid=good; invalid["preset"]="custom"; rejects([&]{validate(invalid);});
        invalid=good; invalid["tint"][1]=-0.1; rejects([&]{validate(invalid);});
        invalid=good; invalid["tint"][1]=1.1; rejects([&]{validate(invalid);});
        invalid=good; invalid["tint"][1]="0.5"; rejects([&]{validate(invalid);});
        invalid=good; invalid["tint"][1]=true; rejects([&]{validate(invalid);});
        invalid=good; invalid["tint"][1]=std::numeric_limits<double>::infinity(); rejects([&]{validate(invalid);});
        invalid=good; invalid["tint"].push_back(1); rejects([&]{validate(invalid);});
        invalid=good; invalid["shader"]="external.frag"; rejects([&]{validate(invalid);});
        invalid=document(good); invalid["version"]=2; rejects([&]{parse(invalid);});
        invalid=document(good); invalid["version"]=1.0; rejects([&]{parse(invalid);});
        invalid=document(good); invalid["format"]="Other"; rejects([&]{parse(invalid);});
        invalid=document(good); invalid.erase("material"); rejects([&]{parse(invalid);});
        const std::string id="1ee5caf0-35c0-4484-8133-ba4329b532c4:42";
        Json imported={{"preset","none"},{"tint",{1,1,1}},{"texture",id}};
        check(parse(document(imported))==imported);
        for(const auto* bad:{"../outside.png","C:/image.png","engine:cube","1ee5caf0-35c0-4484-8133-ba4329b532c4:0"}){
            auto v=imported;v["texture"]=bad;rejects([&]{validate(v);});
        }
        invalid=imported;invalid["preset"]="brick";rejects([&]{validate(invalid);});
        Json old={{"format","StratumMaterial"},{"version",2},{"material",imported},{"graph",{{"nodes",Json::array()}}}};
        check(read_legacy_descriptor(old)==imported);check(read_legacy_descriptor(document(good))==good);
        old["material"]["texture"]="../escape";rejects([&]{read_legacy_descriptor(old);});
        old["material"]=imported;old.erase("graph");rejects([&]{read_legacy_descriptor(old);});
        std::cout<<"PASS read-only v2 descriptor compatibility, no graph evaluation\n";
        std::cout<<"PASS imported albedo reference validation\n";
        std::cout<<"PASS six presets, strict format and version, numeric bounds, nonfinite/unknown properties\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
