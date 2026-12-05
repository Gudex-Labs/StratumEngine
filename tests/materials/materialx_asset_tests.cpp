#include <stratum/materialx_asset.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace mx= stratum::materials::mxasset;
using mx::Json;
static void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
static std::string replace(std::string s,std::string_view from,std::string_view to){auto at=s.find(from);check(at!=s.npos,"Test replacement missing");s.replace(at,from.size(),to);return s;}
static void reject(const mx::Library& library,const std::string& xml,const char* name){try{(void)library.inspect(xml);}catch(const std::exception&){return;}throw std::runtime_error(std::string("Expected rejection: ")+name);}
static bool texture_port(const Json& blocks,const char* name,const char* id,bool linearData){
    for(const auto& block:blocks)for(const auto& port:block.at("ports"))
        if(port.at("variable")==name&&port.at("type")=="filename"&&port.at("value")==id&&
            port.value("linearData",false)==linearData)return true;
    return false;
}
static constexpr const char* baseId="1ee5caf0-35c0-4484-8133-ba4329b532c4:1";
static constexpr const char* roughId="1ee5caf0-35c0-4484-8133-ba4329b532c4:2";
static constexpr const char* normalId="1ee5caf0-35c0-4484-8133-ba4329b532c4:3";
static const std::string mapped=R"MX(<materialx version="1.39">
  <image name="base_tex" type="color3"><input name="file" type="filename" value="1ee5caf0-35c0-4484-8133-ba4329b532c4:1"/></image>
  <image name="rough_tex" type="float"><input name="file" type="filename" value="1ee5caf0-35c0-4484-8133-ba4329b532c4:2"/></image>
  <image name="normal_tex" type="vector3"><input name="file" type="filename" value="1ee5caf0-35c0-4484-8133-ba4329b532c4:3"/></image>
  <normalmap name="normal_map" type="vector3"><input name="in" type="vector3" nodename="normal_tex"/><input name="scale" type="float" value="0.8"/></normalmap>
  <standard_surface name="surface" type="surfaceshader">
    <input name="base_color" type="color3" nodename="base_tex"/>
    <input name="specular_roughness" type="float" nodename="rough_tex"/>
    <input name="normal" type="vector3" nodename="normal_map"/>
    <input name="metalness" type="float" value="0.7"/>
  </standard_surface>
  <surfacematerial name="material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="surface"/></surfacematerial>
</materialx>)MX";
int main(int argc,char** argv){try{
    check(argc==2||argc==3,"Expected MaterialX library root and optional output directory");
    mx::Library library(argv[1]);
    const auto blank=library.create();const auto blankDoc=library.inspect(blank);
    check(blankDoc.at("format")=="MaterialX"&&blankDoc.at("nodeCount")==2&&blankDoc.at("textures").empty(),"Default upstream document");
    const auto inspected=library.inspect(mapped);
    check(inspected.at("nodeCount")==6&&inspected.at("textures")==Json::array({baseId,roughId,normalId}),"Independent stable texture references");
    check(library.inspect(inspected.at("xml").get<std::string>())==inspected,"Canonical XML round trip");
    const auto total=library.catalog(0,1).at("total").get<unsigned>();check(total>100,"Missing standard library NodeDefs");
    bool normal=false,standard=false,math=false;unsigned seen=0;std::string previous;
    for(unsigned page=0;page<total;page+=16){const auto data=library.catalog(page,16);for(const auto& d:data.at("items")){
        const auto id=d.at("id").get<std::string>();check(id>previous,"Stable unique catalog order");previous=id;++seen;
        if(id=="ND_normalmap_float")normal=d.at("inputs").size()>0;
        if(id=="ND_standard_surface_surfaceshader")standard=d.at("inputs").size()>10;
        if(d.at("category")=="multiply")math=true;
    }}
    check(total==seen&&normal&&standard&&math,"Catalog missing expected upstream definitions");
    const auto report=library.generate(mapped);check(report.at("execution")=="not-executed","ShaderGen report must not claim GPU execution");
    check(report.at("previewCompatibility").at("opaqueStandardSurface")==true,"Opaque mapped surface preview profile");
    const auto transmission=library.generate(replace(mapped,"<input name=\"metalness\" type=\"float\" value=\"0.7\"/>","<input name=\"transmission\" type=\"float\" value=\"0.5\"/>"));
    check(transmission.at("previewCompatibility").at("opaqueStandardSurface")==false,"Non-opaque pass must be explicitly unsupported");
    for(const auto* backend:{"openGL","vulkan"}){
        const auto& data=report.at(backend);const auto& blocks=data.at("fragmentInterface").at("uniforms");
        check(texture_port(blocks,"base_tex_file",baseId,false)&&texture_port(blocks,"rough_tex_file",roughId,true)&&
            texture_port(blocks,"normal_tex_file",normalId,true),"Color and data shader sampler metadata");
        const auto vert=data.at("vertex").get<std::string>(),frag=data.at("fragment").get<std::string>();
        check(vert.find("void main")!=vert.npos&&frag.find("void main")!=frag.npos,"Incomplete upstream shaders");
        check(frag.find("mx_normalmap")!=frag.npos,"Upstream normal mapping implementation missing");
        check(vert.find("i_bitangent")!=vert.npos,"Explicit bitangent required for mirrored UV support in runtime");
        check(frag.find("u_envRadiance")!=frag.npos&&frag.find("u_envIrradiance")!=frag.npos&&frag.find("mx_ggx_importance_sample_VNDF")!=frag.npos,"MaterialX FIS environment code missing");
        check(frag.find("mx_directional_light")!=frag.npos,"Upstream directional light binding missing");
        check(frag.find(baseId)==frag.npos&&frag.find(roughId)==frag.npos&&frag.find(normalId)==frag.npos,"Asset IDs leaked into GLSL");
        if(argc==3){std::filesystem::create_directories(argv[2]);auto root=std::filesystem::path(argv[2])/backend;std::ofstream(root.string()+".vert")<<vert;std::ofstream(root.string()+".frag")<<frag;}
        std::cout<<"PASS "<<backend<<" ShaderGen, "<<vert.size()<<" vertex bytes, "<<frag.size()<<" fragment bytes, 3 independent resource IDs\n";
    }
    const auto moved=replace(mapped,"name=\"base_tex\" type=\"color3\"","name=\"base_tex\" type=\"color3\" xpos=\"100\" ypos=\"200\"");
    check(library.generate(moved)==report,"Editor positions changed upstream shader source or resource interface");
    const auto annotated=replace(mapped,"<materialx version=\"1.39\">",
        "<materialx version=\"1.39\"><!--stratum-box [\"box1\",12,20,240,160,\"Texture maps\"]-->");
    const auto annotatedXml=library.inspect(annotated).at("xml").get<std::string>();
    check(annotatedXml.find("<!--stratum-box ")!=annotatedXml.npos,"Editor comments survive native serialization");
    check(library.generate(annotatedXml)==report,"Editor comments changed upstream shader source or resource interface");
    reject(library,replace(mapped,baseId,"../base.png"),"external file path");
    reject(library,replace(mapped,roughId,"C:/secret.png"),"absolute file path");
    reject(library,replace(mapped,"nodename=\"rough_tex\"","nodename=\"base_tex\""),"mismatched types");
    reject(library,replace(mapped,"nodename=\"normal_tex\"","nodename=\"normal_map\""),"cycle");
    reject(library,replace(mapped,"<image name=\"base_tex\"","<unknown name=\"base_tex\""),"unknown definition");
    reject(library,replace(mapped,"<materialx version=\"1.39\">","<materialx version=\"1.39\"><xi:include href=\"secret.mtlx\"/>"),"include");
    reject(library,replace(mapped,"<materialx version=\"1.39\">","<materialx version=\"1.39\"><implementation name=\"IM_test\" file=\"external.glsl\"/>"),"custom implementation");
    reject(library,replace(mapped,"<materialx version=\"1.39\">","<materialx version=\"1.39\" fileprefix=\"../\">"),"file prefix");
    reject(library,std::string(mx::max_document_bytes+1,'x'),"size limit");
    reject(library,replace(mapped,"nodename=\"surface\"",""),"missing surface connection");
    reject(library,replace(mapped,"<input name=\"file\" type=\"filename\" value=\"1ee5caf0-35c0-4484-8133-ba4329b532c4:1\"/>",""),"implicit file");
    check(library.generate(blank).at("compiler")=="MaterialX ShaderGen","Rejected documents corrupted later generation");
    std::cout<<"PASS native XML, "<<total<<" NodeDef candidates, round-trip, layout-independent generation and rejection tests\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
