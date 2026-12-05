#pragma once
#include <stratum/material_asset.hpp>
#include <functional>
#include <map>
#include <set>
namespace stratum::materials {
// v1 graph retains the opaque albedo descriptor for legacy compatibility.
inline constexpr std::array<std::string_view,5> pbr_pins{"Metallic","Specular","Roughness","Emissive Color","Ambient Occlusion"};
inline bool pbr_pin(std::string_view pin){return std::ranges::find(pbr_pins,pin)!=pbr_pins.end();}
inline constexpr size_t graph_limit=12000;
inline constexpr size_t graph_texture_limit=8;
inline constexpr std::string_view texture_channels="rgba";
struct GraphValue { std::array<double,3> rgb{1,1,1}; std::string preset="none",texture; bool scalar=false; bool source()const{return preset!="none"||!texture.empty();} };
inline Json compile_graph(const Json& graph){
    require(graph.is_object()&&graph.size()==3&&graph.contains("version")&&graph.at("version").is_number_integer()&&
        (graph.at("version")==1||graph.at("version")==2)&&graph.contains("nodes")&&graph.contains("links")&&
        graph.dump().size()<=graph_limit,"Invalid or oversized material graph");
    const bool multiple=graph.at("version")==2;
    const auto& nodes=graph.at("nodes");const auto& links=graph.at("links");
    require(nodes.is_array()&&!nodes.empty()&&nodes.size()<=32&&links.is_array()&&links.size()<=64,"Material graph limit: 32 nodes / 64 links");
    std::map<std::string,const Json*> byId;std::map<std::string,std::string> kinds;std::string output;
    for(const auto& n:nodes){
        require(n.is_object()&&n.size()==5&&n.contains("id")&&n.contains("type")&&n.contains("x")&&n.contains("y")&&n.contains("value"),"Invalid graph node");
        const auto id=n.at("id").get<std::string>(),type=n.at("type").get<std::string>();
        require(!id.empty()&&id.size()<=32&&std::ranges::all_of(id,[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';})&&byId.emplace(id,&n).second,"Invalid or duplicate node ID");
        for(auto k:{"x","y"})require(n.at(k).is_number()&&std::abs(n.at(k).get<double>())<=100000,"Invalid node position");
        require(type=="Output"||type=="Constant"||type=="ScalarParameter"||type=="VectorParameter"||type=="TextureSample"||type=="SurfacePreset"||type=="Multiply"||type=="Add"||type=="OneMinus"||type=="Reroute"||type=="Comment"||(multiple&&type=="TextureChannel"),"Unsupported graph expression");
        kinds[id]=type;const auto& v=n.at("value");
        if(type=="Output"){require(output.empty()&&v.is_null(),"Expected one Material Output");output=id;}
        else if(type=="Constant"||type=="ScalarParameter")require(v.is_number()&&std::isfinite(v.get<double>())&&v.get<double>()>=0&&v.get<double>()<=1,"Invalid scalar constant");
        else if(type=="VectorParameter") (void)validate({{"preset","none"},{"tint",v}});
        else if(type=="TextureSample")require(v.is_string()&&valid_texture_id(v.get<std::string>()),"Invalid texture ID");
        else if(type=="TextureChannel"){
            require(v.is_object()&&v.size()==2&&v.contains("texture")&&v.contains("channel")&&
                    v.at("texture").is_string()&&v.at("channel").is_string()&&
                    valid_texture_id(v.at("texture").get_ref<const std::string&>()),"Invalid texture channel settings");
            const auto& channel=v.at("channel").get_ref<const std::string&>();
            require(channel.size()==1&&texture_channels.find(channel.front())!=texture_channels.npos,"Choose Red, Green, Blue or Alpha");
        }
        else if(type=="SurfacePreset")(void)validate({{"preset",v},{"tint",{1,1,1}}});
        else if(type=="Comment"){
            require(v.is_object()&&v.size()==3&&v.contains("text")&&v.contains("width")&&v.contains("height"),"Invalid comment");
            require(v.at("text").is_string()&&v.at("text").get_ref<const std::string&>().size()<=256,"Comment text limit");
            for(auto key:{"width","height"})require(v.at(key).is_number()&&v.at(key).get<double>()>=80&&v.at(key).get<double>()<=8192,"Invalid comment extent");
        }else require(v.is_null(),"Unexpected expression value");
    }
    require(!output.empty(),"Missing Material Output");
    std::map<std::pair<std::string,std::string>,std::string> inputs;
    for(const auto& l:links){require(l.is_object()&&l.size()==3&&l.contains("from")&&l.contains("to")&&l.contains("pin"),"Invalid connection");
        const auto from=l.at("from").get<std::string>(),to=l.at("to").get<std::string>(),pin=l.at("pin").get<std::string>();
        require(byId.contains(from)&&byId.contains(to)&&kinds.at(from)!="Output"&&kinds.at(from)!="Comment"&&from!=to,"Invalid connection endpoints");
        const auto& type=kinds.at(to);require((type=="Output"&&(pin=="Base Color"||pbr_pin(pin)))||((type=="Multiply"||type=="Add")&&(pin=="A"||pin=="B"))||((type=="OneMinus"||type=="Reroute")&&pin=="Input"),"Invalid input pin");
        require(inputs.emplace(std::pair{to,pin},from).second,"Input already connected");
    }
    std::set<std::string> visiting,done;
    std::function<void(const std::string&)> cycle=[&](const std::string& id){if(done.contains(id))return;require(visiting.insert(id).second,"Material graph cycle");for(const auto& [key,from]:inputs)if(key.first==id)cycle(from);visiting.erase(id);done.insert(id);};
    for(const auto& [id,node]:byId)cycle(id);
    std::map<std::string,GraphValue> cache;
    std::set<std::pair<std::string,std::string>> bindings;
    std::function<GraphValue(const std::string&)> eval=[&](const std::string& id)->GraphValue{
        if(cache.contains(id))return cache.at(id);
        const auto& type=kinds.at(id);const auto& v=byId.at(id)->at("value");GraphValue out;
        auto input=[&](const char* pin){const auto it=inputs.find({id,pin});require(it!=inputs.end(),"Connect all inputs on reachable expressions");return eval(it->second);};
        if(type=="Output"){if(inputs.contains({id,"Base Color"}))out=input("Base Color");else out.rgb={.75,.78,.82};}
        else if(type=="Constant"||type=="ScalarParameter"){out.rgb.fill(v.get<double>());out.scalar=true;}
        else if(type=="VectorParameter")out.rgb=v.get<std::array<double,3>>();
        else if(type=="TextureSample"){out.texture=v.get<std::string>();require(!out.texture.empty(),"Choose a texture on Texture Sample");}
        else if(type=="TextureChannel"){
            out.texture=v.at("texture").get<std::string>();out.scalar=true;
            require(!out.texture.empty(),"Choose a texture on Texture Channel");
        }
        else if(type=="SurfacePreset")out.preset=v.get<std::string>();
        else if(type=="Reroute")out=input("Input");
        else if(type=="OneMinus"){
            out=input("Input");require(multiple||!out.source(),"OneMinus requires constant inputs in this graph version");
            for(auto& c:out.rgb)c=1-c;
        }
        else {
            const auto a=input("A"),b=input("B");
            require(multiple||(type=="Multiply"?!(a.source()&&b.source()):!a.source()&&!b.source()),
                    "This graph version supports one texture or preset multiplied by constants");
            out=a.source()?a:b;out.scalar=a.scalar&&b.scalar;
            for(size_t i=0;i<3;++i)out.rgb[i]=type=="Multiply"?a.rgb[i]*b.rgb[i]:std::min(1.0,a.rgb[i]+b.rgb[i]);
        }
        if(type=="TextureSample"||type=="TextureChannel")bindings.emplace("texture",out.texture);
        if(type=="SurfacePreset"&&out.source())bindings.emplace("preset",out.preset);
        cache.emplace(id,out);return out;
    };
    const auto result=eval(output);
    // Additional surface inputs use constant typed expressions in M.4a.
    // No texture resource may be silently dropped from a PBR input.
    for(const auto pin:pbr_pins){const auto it=inputs.find({output,std::string(pin)});if(it==inputs.end())continue;
        const auto value=eval(it->second);
        require(multiple||!value.source(),"Invalid input pin: this graph version requires constant PBR expressions");
        require(pin=="Emissive Color"||value.scalar,"Invalid input pin: PBR scalar input requires Float");
    }
    require(bindings.size()<=graph_texture_limit,"A material can use up to eight distinct textures and presets");
    Json material={{"preset",result.preset},{"tint",result.rgb}};if(!result.texture.empty())material["texture"]=result.texture;return validate(material);
}
inline Json graph_document(const Json& graph){return {{"format","StratumMaterial"},{"version",2},{"material",compile_graph(graph)},{"graph",graph}};}
inline Json parse_graph_document(const Json& data){
    if(data.value("version",0)==1)return parse(data);
    require(data.is_object()&&data.size()==4&&data.at("format")=="StratumMaterial"&&data.at("version").is_number_integer()&&data.at("version")==2,"Invalid material asset format or version");
    const auto compiled=compile_graph(data.at("graph"));require(compiled==validate(data.at("material")),"Material graph/cache mismatch");return compiled;
}
}
