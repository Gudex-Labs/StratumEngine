#include <MaterialXCore/Document.h>
#include <MaterialXFormat/Util.h>
#include <MaterialXFormat/XmlIo.h>
#include <MaterialXGenGlsl/GlslShaderGenerator.h>
#include <MaterialXGenGlsl/VkShaderGenerator.h>
#include <MaterialXGenShader/GenContext.h>
#include <MaterialXGenShader/Shader.h>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace mx=MaterialX;
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){try{
    check(argc==2||argc==3,"MaterialX resource root [optional source output directory]");
    const mx::FileSearchPath search(argv[1]);
    auto library=mx::createDocument();
    mx::loadLibraries({"libraries"},search,library);
    check(bool(library->getNodeDef("ND_standard_surface_surfaceshader")),"Standard Surface missing");
    check(bool(library->getNodeDef("ND_normalmap_float")),"Normal map library missing");
    // This is a native MaterialX document, not the retired Stratum graph schema.
    auto doc=mx::createDocument();doc->setDataLibrary(library);
    mx::readFromXmlString(doc,R"MX(<materialx version="1.39">
      <image name="base_tex" type="color3"><input name="file" type="filename" value="base.png"/></image>
      <image name="rough_tex" type="float"><input name="file" type="filename" value="roughness.png"/></image>
      <image name="normal_tex" type="vector3"><input name="file" type="filename" value="normal.png"/></image>
      <normalmap name="normal_map" type="vector3"><input name="in" type="vector3" nodename="normal_tex"/><input name="scale" type="float" value="0.8"/></normalmap>
      <standard_surface name="stratum_probe_surface" type="surfaceshader">
        <input name="base_color" type="color3" nodename="base_tex"/>
        <input name="specular_roughness" type="float" nodename="rough_tex"/>
        <input name="metalness" type="float" value="0.7"/>
        <input name="normal" type="vector3" nodename="normal_map"/>
      </standard_surface>
      <surfacematerial name="stratum_probe_material" type="material"><input name="surfaceshader" type="surfaceshader" nodename="stratum_probe_surface"/></surfacematerial>
    </materialx>)MX",search);
    std::string errors;const auto valid=doc->validate(&errors);
    if(!valid)throw std::runtime_error(errors);
    auto mat=doc->getNode("stratum_probe_material");check(bool(mat),"Material node missing");
    const auto xml=mx::writeToXmlString(doc);
    auto reopened=mx::createDocument();reopened->setDataLibrary(library);mx::readFromXmlString(reopened,xml,search);
    errors.clear();check(reopened->validate(&errors),"MaterialX XML round-trip failed");
    unsigned backendIndex=0;
    for(const auto& generator:{mx::GlslShaderGenerator::create(),mx::VkShaderGenerator::create()}){
        const char* backend=backendIndex++==0?"opengl":"vulkan";
        mx::GenContext context(generator);context.registerSourceCodeSearchPath(search);
        generator->registerTypeDefs(library);
        auto shader=generator->generate("stratum_mx_foundation_probe",mat,context);
        check(bool(shader),"MaterialX ShaderGen returned no shader");
        const auto& vs=shader->getSourceCode(mx::Stage::VERTEX);const auto& fs=shader->getSourceCode(mx::Stage::PIXEL);
        check(!vs.empty()&&!fs.empty(),"Missing generated shader stage");
        // Each image must survive graph optimization as a separate sampler.
        for(const auto* sampler:{"base_tex_file","rough_tex_file","normal_tex_file"})
            check(fs.find(sampler)!=std::string::npos,"Missing independent image sampler");
        if(argc==3){std::filesystem::create_directories(argv[2]);const auto base=std::filesystem::path(argv[2])/backend;std::ofstream(base.string()+".vert")<<vs;std::ofstream(base.string()+".frag")<<fs;}
        std::cout<<"PASS upstream MaterialX "<<backend<<": vertex "<<vs.size()<<" bytes, fragment "<<fs.size()<<" bytes, 3 independent image samplers\n";
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
