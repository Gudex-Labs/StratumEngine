#include <stratum/materialx_asset.hpp>
#include "materialx_shadows.hpp"
#include "materialx_surface_settings.hpp"
#include <stratum/texture_reference.hpp>
#include <MaterialXCore/Document.h>
#include <MaterialXFormat/Util.h>
#include <MaterialXFormat/XmlIo.h>
#include <MaterialXGenGlsl/GlslShaderGenerator.h>
#include <MaterialXGenGlsl/VkShaderGenerator.h>
#include <MaterialXGenShader/GenContext.h>
#include <MaterialXGenShader/Shader.h>
#include <MaterialXGenShader/ShaderNode.h>
#include <MaterialXGenShader/ShaderStage.h>
#include <algorithm>
#include <functional>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace stratum::materials::mxasset {
namespace mx=MaterialX;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
std::string utf8(const std::filesystem::path& path){auto s=path.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
bool identifier(std::string_view s){return !s.empty()&&s.size()<=64&&std::ranges::all_of(s,[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';});}
void attributes(const mx::ElementPtr& element,std::initializer_list<std::string_view> allowed){
    for(const auto& key:element->getAttributeNames())require(std::ranges::find(allowed,key)!=allowed.end(),"Unsupported MaterialX attribute");
}
bool candidate(const mx::NodeDefPtr& def){
    if(!def||def->getType()=="lightshader"||def->getType()=="volumeshader"||def->getType()=="displacementshader")return false;
    return bool(def->getImplementation("genglsl"))||def->getNodeString()=="surfacematerial";
}
size_t noncomment_children(const mx::Element& element){
    return std::ranges::count_if(element.getChildren(),[](const auto& child){
        return !child->template isA<mx::CommentElement>();
    });
}
Json port(const mx::ValueElementPtr& p){return {{"name",p->getName()},{"type",p->getType()},{"value",p->getValueString()},{"doc",p->getDocString()}};}
Json block_report(const mx::VariableBlockMap& blocks,const std::set<std::string>& dataPorts){
    Json result=Json::array();
    for(const auto& [key,block]:blocks){
        Json ports=Json::array();
        for(const auto* p:block->getVariableOrder()){
            auto value=Json{{"name",p->getName()},{"variable",p->getVariable()},{"type",p->getType().getName()},
                {"value",p->getValueString()},{"path",p->getPath()},{"semantic",p->getSemantic()}};
            if(p->getType().getName()=="filename"&&dataPorts.contains(p->getPath()))value["linearData"]=true;
            ports.push_back(std::move(value));
        }
        result.push_back({{"key",key},{"name",block->getName()},{"instance",block->getInstance()},{"ports",std::move(ports)}});
    }
    std::sort(result.begin(),result.end(),[](const Json& a,const Json& b){return a.at("key")<b.at("key");});return result;
}
Json stage_report(const mx::ShaderStage& stage,const std::set<std::string>& dataPorts){
    return {{"uniforms",block_report(stage.getUniformBlocks(),dataPorts)},
        {"inputs",block_report(stage.getInputBlocks(),dataPorts)},{"outputs",block_report(stage.getOutputBlocks(),dataPorts)}};
}
}
struct Library::Impl {
    mx::DocumentPtr library=mx::createDocument();
    mx::FileSearchPath search;
    std::vector<mx::NodeDefPtr> definitions;
    explicit Impl(const std::filesystem::path& root){
        require(std::filesystem::is_directory(root/"libraries"/"stdlib")&&std::filesystem::is_directory(root/"libraries"/"bxdf"),"MaterialX standard library not installed");
        search.append(mx::FilePath(utf8(root)));
        mx::loadLibraries({mx::FilePath(utf8(root/"libraries"))},search,library);
        require(bool(library->getNodeDef("ND_standard_surface_surfaceshader")),"MaterialX Standard Surface missing");
        for(const auto& d:library->getNodeDefs())if(candidate(d))definitions.push_back(d);
        std::ranges::sort(definitions,{},[](const auto& d){return d->getName();});
    }
    mx::DocumentPtr parse(std::string_view xml,std::vector<std::string>& textures) const {
        require(!xml.empty()&&xml.size()<=max_document_bytes&&xml.find('\0')==xml.npos,"MaterialX document exceeds size limit or is empty");
        // No custom definitions, external includes or source files in an authored project document.
        require(xml.find("<!DOCTYPE")==xml.npos&&xml.find("<!ENTITY")==xml.npos&&xml.find("xi:include")==xml.npos,"External XML declarations/includes are not supported");
        mx::XmlReadOptions options;options.upgradeVersion=false;options.readComments=true;
        options.readXIncludeFunction=[](auto, const auto&, const auto&,const auto*){throw std::invalid_argument("MaterialX XInclude forbidden");};
        auto doc=mx::createDocument();doc->setDataLibrary(library);
        mx::readFromXmlString(doc,std::string(xml),{},&options);
        attributes(doc,{"version","doc","colorspace","stratumBlend","stratumOpacityCutoff","stratumTwoSided"});
        (void)surfaceSettings(doc,nullptr);
        require(doc->getAttribute("version")=="1.39","Expected MaterialX 1.39 document");
        auto nodes=doc->getNodes();require(nodes.size()==noncomment_children(*doc)&&nodes.size()>=2&&nodes.size()<=128,"Expected a flat MaterialX node document (2 to 128 nodes)");
        unsigned materials=0;size_t inputs=0;
        for(const auto& node:nodes){
            require(identifier(node->getName()),"Invalid MaterialX node name");
            attributes(node,{"name","type","nodedef","version","xpos","ypos","doc","colorspace","uiname","uifolder"});
            auto def=node->getNodeDef("genglsl");
            require(candidate(def)&&library->getNodeDef(def->getName())==def&&node->getCategory()==def->getNodeString()&&node->getType()==def->getType(),"Unsupported MaterialX node definition");
            if(node->getType()=="material") {
                require(node->getCategory()=="surfacematerial","Expected surface material");
                const auto surface=node->getInput("surfaceshader");
                require(surface&&surface->hasAttribute("nodename"),"Surface material requires a connected surface shader");
                ++materials;
            }
            const auto ports=node->getInputs();require(ports.size()==noncomment_children(*node),"Only node inputs are supported inside nodes");
            for(const auto& input:ports){
                require(++inputs<=1024&&!noncomment_children(*input),"MaterialX input capacity exceeded");
                attributes(input,{"name","type","value","nodename","output","colorspace","doc","uiname","uifolder"});
                auto declared=def->getActiveInput(input->getName());require(bool(declared)&&declared->getType()==input->getType(),"Invalid MaterialX input type or name");
                if(input->hasAttribute("nodename"))require(!input->hasAttribute("value")&&bool(doc->getNode(input->getAttribute("nodename"))),"Invalid MaterialX input connection");
                else require(!input->hasAttribute("output"),"Output selector requires a connection");
                if(input->hasAttribute("value")){
                    const auto value=input->getValue();require(bool(value),"Invalid MaterialX typed input value");
                    if(value->isA<float>())require(std::isfinite(value->asA<float>()),"Non-finite MaterialX input");
                    const auto finite=[&]<class T>(){if(value->isA<T>()){const auto& data=value->asA<T>();for(size_t i=0;i<T::numElements();++i)require(std::isfinite(data[i]),"Non-finite MaterialX vector input");}};
                    finite.template operator()<mx::Vector2>();finite.template operator()<mx::Vector3>();finite.template operator()<mx::Vector4>();finite.template operator()<mx::Color3>();finite.template operator()<mx::Color4>();
                    // Stock string inputs are enumerations/geometry property names. Avoid arbitrary source fragments.
                    if(input->getType()=="string")require(input->getValueString().empty()||identifier(input->getValueString()),"Expected MaterialX string enum or identifier");
                }
                if(input->getType()=="filename"){
                    // Image resources are bound by stable Stratum IDs. No arbitrary file IO.
                    const auto value=input->getValueString();require(!value.empty()&&valid_texture_id(value)&&!input->hasAttribute("nodename"),"Filename must be a Stratum texture asset ID");
                    textures.push_back(value);
                }
            }
            // Prevent implicitly inherited file paths (including external filenames in stock defaults).
            for(const auto& input:def->getActiveInputs())if(input->getType()=="filename")require(bool(node->getInput(input->getName())),"Image node requires an explicit texture asset ID");
        }
        require(materials==1,"Expected exactly one surface material");
        std::map<std::string,unsigned> state;
        std::function<void(const mx::NodePtr&,unsigned)> visit=[&](const mx::NodePtr& n,unsigned depth){
            require(depth<=64,"MaterialX graph depth exceeds limit");auto& mark=state[n->getName()];require(mark!=1,"MaterialX graph cycle");if(mark==2)return;mark=1;
            for(const auto& p:n->getInputs())if(p->hasAttribute("nodename"))visit(doc->getNode(p->getAttribute("nodename")),depth+1);mark=2;
        };
        for(const auto& n:nodes)visit(n,0);
        std::string errors;if(!doc->validate(&errors))throw std::invalid_argument("MaterialX validation: "+errors.substr(0,1500));
        std::ranges::sort(textures);textures.erase(std::unique(textures.begin(),textures.end()),textures.end());require(textures.size()<=16,"MaterialX document texture capacity exceeded");
        return doc;
    }
};
Library::Library(const std::filesystem::path& root):impl_(std::make_unique<Impl>(root)){}
Library::~Library()=default;
std::string Library::create(std::string_view baseColorTexture) const {
    auto doc=mx::createDocument();doc->setDataLibrary(impl_->library);
    auto surface=doc->addNode("standard_surface","surface","surfaceshader");
    if(baseColorTexture.empty()){
        surface->setInputValue("base_color",mx::Color3(0.75f,0.78f,0.82f),"color3");
    }else{
        auto image=doc->addNode("image","base_color_map","color3");
        image->setInputValue("file",std::string(baseColorTexture),"filename");
        surface->setConnectedNode("base_color",image);
        surface->setInputValue("specular_roughness",0.55f,"float");
    }
    auto material=doc->addNode("surfacematerial","material","material");material->setConnectedNode("surfaceshader",surface);
    mx::XmlWriteOptions options;options.writeXIncludeEnable=false;
    auto xml=mx::writeToXmlString(doc,&options);(void)inspect(xml);return xml;
}
Json Library::inspect(std::string_view xml) const {
    std::vector<std::string> textures;auto doc=impl_->parse(xml,textures);mx::XmlWriteOptions options;options.writeXIncludeEnable=false;
    auto canonical=mx::writeToXmlString(doc,&options);require(canonical.size()<=max_document_bytes,"Canonical MaterialX document exceeds size limit");
    return {{"xml",std::move(canonical)},{"textures",textures},{"nodeCount",doc->getNodes().size()},{"format","MaterialX"},{"version","1.39"}};
}
Json Library::catalog(unsigned offset,unsigned count) const {
    require(count>0&&count<=16&&offset<=impl_->definitions.size(),"Invalid NodeDef catalog page");Json items=Json::array();
    for(size_t i=offset;i<std::min(impl_->definitions.size(),size_t(offset)+count);++i){const auto& d=impl_->definitions[i];Json ins=Json::array(),outs=Json::array();
        for(const auto& p:d->getActiveInputs())ins.push_back(port(p));for(const auto& p:d->getActiveOutputs())outs.push_back(port(p));
        items.push_back({{"id",d->getName()},{"category",d->getNodeString()},{"group",d->getNodeGroup()},
            {"type",d->getType()},{"version",d->getVersionString()},{"defaultVersion",d->getDefaultVersion()},
            {"doc",d->getDocString()},{"inputs",std::move(ins)},{"outputs",std::move(outs)}});
    }
    return {{"total",impl_->definitions.size()},{"offset",offset},{"items",std::move(items)},{"status","shadergen-candidates-not-runtime-verified"}};
}
Json Library::generate(std::string_view xml) const {
    std::vector<std::string> textures;auto doc=impl_->parse(xml,textures);mx::NodePtr mat;
    std::set<std::string> dataPorts;
    for(const auto& node:doc->getNodes()){
        const auto& type=node->getType();
        if(type=="material")mat=node;
        // Color nodes retain their imported color space. Scalar and vector image nodes consume numeric data.
        const auto file=node->getInput("file");
        if(file&&(type=="float"||type=="vector2"||type=="vector3"||type=="vector4")&&
            (node->getCategory()=="image"||node->getCategory()=="tiledimage"))
            dataPorts.insert(file->getNamePath());
    }
    // ShaderGen supports more than this runtime. Reject unsupported surface/pass
    // contracts at submission, not at document authoring or source inspection.
    std::string previewUnsupported;
    const auto surface=mat->getConnectedNode("surfaceshader");
    const auto render=surfaceSettings(doc,surface);
    if(!surface||surface->getCategory()!="standard_surface")previewUnsupported="Preview requires Standard Surface";
    else {
        const auto nonzero=[&](const char* name){auto input=surface->getInput(name);if(!input)return false;if(input->hasAttribute("nodename"))return true;const auto value=input->getValue();return value&&(!value->isA<float>()||value->asA<float>()!=0.f);};
        if(nonzero("transmission")||nonzero("subsurface"))previewUnsupported="Transmission and subsurface require additional render passes";
        if(auto input=surface->getInput("thin_walled")){const auto value=input->getValue();if(input->hasAttribute("nodename")||(value&&(!value->isA<bool>()||value->asA<bool>())))previewUnsupported="Thin-walled shading is not supported by the opaque preview";}
        if(render.blend==SurfaceSettings::opaque)surface->removeInput("opacity");
    }
    Json result={{"compiler","MaterialX ShaderGen"},{"textures",textures},{"execution","not-executed"},
        {"previewCompatibility",{{"standardSurface",previewUnsupported.empty()},
            {"opaqueStandardSurface",previewUnsupported.empty()&&render.blend==SurfaceSettings::opaque},{"reason",previewUnsupported}}},
        {"renderState",{{"blend",static_cast<uint32_t>(render.blend)},{"cutoff",render.cutoff},{"twoSided",render.twoSided}}}};
    const auto light=impl_->library->getNodeDef("ND_directional_light");require(bool(light),"MaterialX directional light definition missing");
    for(unsigned backend=0;backend<2;++backend){auto generator=backend==0?mx::GlslShaderGenerator::create():mx::VkShaderGenerator::create();
        generator->registerTypeDefs(impl_->library);mx::GenContext context(generator);context.registerSourceCodeSearchPath(impl_->search);
        auto& options=context.getOptions();options.hwSpecularEnvironmentMethod=mx::SPECULAR_ENVIRONMENT_FIS;options.hwTransmissionRenderMethod=mx::TRANSMISSION_OPACITY;options.hwMaxActiveLightSources=1;options.hwSrgbEncodeOutput=false;options.emitColorTransforms=false;options.hwImplicitBitangents=false;
        options.hwTransparency=render.blend!=SurfaceSettings::opaque;
        mx::HwShaderGenerator::bindLightShader(*light,1,context);
        auto shader=generator->generate("stratum_materialx",mat,context);require(bool(shader),"MaterialX shader generation failed");
        const auto& vs=shader->getSourceCode(mx::Stage::VERTEX);auto fs=shader->getSourceCode(mx::Stage::PIXEL);
        if(previewUnsupported.empty())addCascadeShadows(fs,backend!=0);
        if(previewUnsupported.empty()&&render.blend==SurfaceSettings::masked)maskedColor(fs);
        require(!vs.empty()&&!fs.empty()&&vs.size()+fs.size()<=400000,"MaterialX generated shader size exceeded");
        result[backend==0?"openGL":"vulkan"]={{"vertex",vs},{"fragment",fs},
            {"vertexInterface",stage_report(shader->getStage(mx::Stage::VERTEX),dataPorts)},
            {"fragmentInterface",stage_report(shader->getStage(mx::Stage::PIXEL),dataPorts)}};
    }
    return result;
}
}
