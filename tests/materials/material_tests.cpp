#include <stratum/material_graph.hpp>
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
        auto node=[](const char* id,const char* type,Json value){return Json{{"id",id},{"type",type},{"x",0},{"y",0},{"value",value}};};
        auto link=[](const char* from,const char* to,const char* pin){return Json{{"from",from},{"to",to},{"pin",pin}};};
        Json graph={{"version",1},{"nodes",Json::array({node("sample","TextureSample",id),node("tint","VectorParameter",{.5,.25,1.0}),node("math","Multiply",nullptr),node("output","Output",nullptr)})},{"links",Json::array({link("sample","math","A"),link("tint","math","B"),link("math","output","Base Color")})}};
        Json expected={{"preset","none"},{"texture",id},{"tint",{.5,.25,1.0}}};
        check(compile_graph(graph)==expected);check(parse_graph_document(graph_document(graph))==expected);check(parse_graph_document(document(good))==good);
        auto corrupt=graph_document(graph);corrupt["material"]["tint"][0]=.75;rejects([&]{parse_graph_document(corrupt);});
        auto broken=graph;broken["links"][0]["from"]="math";rejects([&]{compile_graph(broken);});
        broken=graph;broken["links"].erase(broken["links"].begin());rejects([&]{compile_graph(broken);});
        broken=graph;broken["nodes"][1]=node("tint","TextureSample",id);rejects([&]{compile_graph(broken);});
        broken=graph;broken["links"].push_back(link("tint","output","Metallic"));rejects([&]{compile_graph(broken);});
        broken=graph;broken["nodes"][0]=node("sample","Constant",.25);broken["nodes"][2]=node("math","Add",nullptr);
        check(compile_graph(broken).at("tint")==Json::array({.75,.5,1.0}));
        broken["nodes"][2]=node("math","OneMinus",nullptr);broken["links"]=Json::array({link("sample","math","Input"),link("math","output","Base Color")});check(compile_graph(broken).at("tint")==Json::array({.75,.75,.75}));
        broken=graph;broken["nodes"].push_back(node("a","Multiply",nullptr));broken["nodes"].push_back(node("b","Multiply",nullptr));broken["links"].push_back(link("a","b","A"));broken["links"].push_back(link("b","a","A"));rejects([&]{compile_graph(broken);});
        auto annotated=graph;annotated["nodes"].push_back(node("note","Comment",{{"text","Texture and tint"},{"width",400},{"height",300}}));
        annotated["nodes"].push_back(node("reroute","Reroute",nullptr));
        annotated["links"][2]=link("math","reroute","Input");annotated["links"].push_back(link("reroute","output","Base Color"));
        check(compile_graph(annotated)==expected);check(parse_graph_document(graph_document(annotated))==expected);
        broken=annotated;broken["links"][2]["from"]="note";rejects([&]{compile_graph(broken);});
        broken=annotated;broken["links"][2]["from"]="output";rejects([&]{compile_graph(broken);});
        broken=annotated;broken["nodes"][4]["value"]["width"]=0;rejects([&]{compile_graph(broken);});
        broken=annotated;broken["nodes"][4]["value"]["text"]=std::string(257,'x');rejects([&]{compile_graph(broken);});
        broken=annotated;broken["links"][0]["from"]="reroute";rejects([&]{compile_graph(broken);});
        std::cout<<"PASS comment persistence, reroute lowering, invalid annotations and cycles\n";
        std::cout<<"PASS material graph native lowering, roundtrip, legacy, cache integrity and invalid edges\n";
        std::cout<<"PASS imported albedo reference validation\n";
        std::cout<<"PASS six presets, strict format and version, numeric bounds, nonfinite/unknown properties\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
