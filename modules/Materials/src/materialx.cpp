#include <stratum/shader_graph.hpp>
#include <stratum/materialx_exchange.hpp>

#include <MaterialXFormat/Util.h>
#include <MaterialXFormat/XmlIo.h>
#include <MaterialXGenGlsl/GlslShaderGenerator.h>
#include <MaterialXGenGlsl/VkShaderGenerator.h>
#include <MaterialXGenShader/GenContext.h>
#include <MaterialXGenShader/ShaderGraph.h>
#include <MaterialXGenShader/ShaderStage.h>
#include <Windows.h>

#include <filesystem>
#include <mutex>

namespace stratum::materials::shader {
namespace {
namespace mx = MaterialX;

struct SurfaceInput {
    const char* pin;
    const char* field;
    Type type;
    float defaultValue;
};

constexpr std::array surfaceInputs{
    SurfaceInput{"Metallic", "metallic", Type::scalar, 0.f},
    SurfaceInput{"Specular", "specular", Type::scalar, .5f},
    SurfaceInput{"Roughness", "roughness", Type::scalar, .5f},
    SurfaceInput{"Emissive Color", "emissive", Type::rgb, 0.f},
    SurfaceInput{"Ambient Occlusion", "ao", Type::scalar, 1.f},
};

struct MaterialXLibrary {
    mx::FileSearchPath searchPath;
    mx::DocumentPtr definitions;
    std::mutex mutex;

    MaterialXLibrary() {
        std::wstring executable(32768, L'\0');
        const auto count = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        require(count > 0 && count < executable.size(), "Cannot locate MaterialX libraries beside the executable");
        executable.resize(count);
        const auto directory = std::filesystem::path(executable).parent_path() / L"materialx";
        const auto utf8 = directory.u8string();
        const mx::FilePath root(std::string(utf8.begin(), utf8.end()));
        searchPath.append(root);
        definitions = mx::createDocument();
        for (const auto file : {"libraries/stdlib/stdlib_defs.mtlx", "libraries/stdlib/stdlib_ng.mtlx",
                                "libraries/stdlib/genglsl/stdlib_genglsl_impl.mtlx", "libraries/targets/genglsl.mtlx",
                                "libraries/bxdf/standard_surface.mtlx"}) {
            mx::loadLibrary(root / mx::FilePath(file), definitions, searchPath);
        }
        require(bool(definitions->getNodeDef("ND_add_float")), "MaterialX standard library is missing");
    }
};

MaterialXLibrary& standard_library() {
    static MaterialXLibrary library;
    return library;
}

const char* mx_type(Type type) {
    return type == Type::scalar ? "float" : "color3";
}

std::string mx_value(Type type, const std::array<double, 3>& value) {
    if (type == Type::scalar) return mx::Value::createValue(static_cast<float>(value[0]))->getValueString();
    return mx::Value::createValue(mx::Color3(static_cast<float>(value[0]), static_cast<float>(value[1]),
                                             static_cast<float>(value[2])))->getValueString();
}

std::string binding_name(size_t index) {
    return "stratum_sample_" + std::to_string(index);
}

class Translation {
public:
    explicit Translation(const Program& program, const mx::DocumentPtr& library,
                         const materialx::TextureResolver* exchange = nullptr)
        : program_(program), document_(mx::createDocument()),
          definition_(exchange ? nullptr : document_->addNodeDef("ND_stratum_surface_values", "multioutput", "stratum_surface_values")),
          graph_(document_->addNodeGraph("NG_stratum_surface_values")),
          promoted_(program.code.size()), exchange_(exchange) {
        document_->setDataLibrary(library);
        if (definition_) {
            graph_->setNodeDefString(definition_->getName());
            for (size_t i = 0; i < program.bindings.size(); ++i) {
                definition_->addInput(binding_name(i), program.extendedBindings ? "color4" : "color3");
            }
        }

        values_.reserve(program.code.size());
        for (size_t i = 0; i < program.code.size(); ++i) {
            try {
                values_.push_back(translate(program.code[i], "stratum_value_" + std::to_string(i)));
            } catch (const std::exception& error) {
                throw std::invalid_argument("MaterialX node " + program.code[i].node + ": " + error.what());
            }
        }
        output("base", Type::rgb, input(program.output, Type::rgb));
        if (program.surfaceOutputs.empty()) return;
        for (const auto& field : surfaceInputs) {
            const auto it = program.surfaceOutputs.find(field.pin);
            if (exchange_ && it == program.surfaceOutputs.end()) continue;
            auto value = it == program.surfaceOutputs.end()
                ? constant(field.type, {field.defaultValue, field.defaultValue, field.defaultValue},
                           "stratum_default_" + std::string(field.field))
                : input(it->second, field.type);
            output(field.field, field.type, value);
        }
    }

    const mx::NodeGraph& graph() const { return *graph_; }
    const mx::DocumentPtr& document() const { return document_; }
    const std::vector<mx::NodePtr>& values() const { return values_; }

private:
    mx::NodePtr node(std::string_view category, Type type, const std::string& name) const {
        return node_definition("ND_" + std::string(category) + "_" + mx_type(type), name);
    }

    mx::NodePtr node_definition(const std::string& definition, const std::string& name) const {
        const auto def = document_->getDataLibrary()->getNodeDef(definition);
        if (!def) throw std::runtime_error("Missing standard MaterialX NodeDef " + definition);
        return graph_->addNodeInstance(def, name);
    }

    mx::NodePtr constant(Type type, const std::array<double, 3>& value, const std::string& name) const {
        auto result = node("constant", type, name);
        result->addInputFromNodeDef("value")->setValueString(mx_value(type, value));
        return result;
    }

    mx::NodePtr input(size_t index, Type type) {
        if (program_.code.at(index).type == type) return values_.at(index);
        require(type == Type::rgb, "Invalid shader conversion");
        auto& result = promoted_.at(index);
        if (!result) {
            result = node("convert_float", Type::rgb, "stratum_splat_" + std::to_string(index));
            result->setConnectedNode("in", values_.at(index));
        }
        return result;
    }

    mx::NodePtr translate(const Instruction& instruction, const std::string& name) {
        const auto type = instruction.type;
        const auto set_one = [type](const mx::InputPtr& port) {
            port->setValueString(mx_value(type, {1., 1., 1.}));
        };
        switch (instruction.op) {
        case Op::literal:
            return constant(type, instruction.value, name);
        case Op::sample: {
            if (exchange_) {
                const auto& binding = program_.bindings.at(instruction.binding);
                require(binding.kind == "texture", "MaterialX exchange cannot represent a Stratum procedural preset");
                const bool channel = instruction.channel >= 0;
                auto image = node_definition(channel ? "ND_image_color4" : "ND_image_color3", channel ? name + "_image" : name);
                image->addInputFromNodeDef("file")->setValueString((*exchange_)(binding.id));
                if (!channel) return image;
                auto result = node_definition("ND_extract_color4", name);
                result->setConnectedNode("in", image);
                result->setInputValue("index", instruction.channel);
                return result;
            }
            if (program_.extendedBindings) {
                auto result = node_definition(instruction.channel < 0 ? "ND_convert_color4_color3" : "ND_extract_color4", name);
                result->addInputFromNodeDef("in")->setInterfaceName(binding_name(instruction.binding));
                if (instruction.channel >= 0) result->setInputValue("index", instruction.channel);
                return result;
            }
            auto result = node("dot", type, name);
            result->addInputFromNodeDef("in")->setInterfaceName(binding_name(instruction.binding));
            return result;
        }
        case Op::multiply:
        case Op::add: {
            const bool add = instruction.op == Op::add;
            auto result = node(add ? "add" : "multiply", type, add ? name + "_sum" : name);
            result->setConnectedNode("in1", input(instruction.a, type));
            result->setConnectedNode("in2", input(instruction.b, type));
            if (!add) return result;
            auto clamp = node("min", type, name);
            clamp->setConnectedNode("in1", result);
            set_one(clamp->addInputFromNodeDef("in2"));
            return clamp;
        }
        case Op::oneMinus: {
            auto result = node("subtract", type, name);
            set_one(result->addInputFromNodeDef("in1"));
            result->setConnectedNode("in2", input(instruction.a, type));
            return result;
        }
        }
        throw std::logic_error("Unknown Stratum shader operation");
    }

    void output(const char* name, Type type, const mx::NodePtr& value) {
        if (definition_) definition_->addOutput(name, mx_type(type));
        graph_->addOutput(name, mx_type(type))->setConnectedNode(value);
    }

    const Program& program_;
    mx::DocumentPtr document_;
    mx::NodeDefPtr definition_;
    mx::NodeGraphPtr graph_;
    std::vector<mx::NodePtr> values_;
    std::vector<mx::NodePtr> promoted_;
    const materialx::TextureResolver* exchange_;
};

std::string sample_argument(SampleSource source, size_t index, bool extended) {
    switch (source) {
    case SampleSource::uniform:
        return "texture(uMaterialTexture" + std::to_string(index) + ", uv)" + (extended ? "" : ".rgb");
    case SampleSource::sceneOpenGL:
        return extended ? "graphSample(uv, " + std::to_string(index) + ")" : "graphSample(uv)";
    case SampleSource::sceneVulkan:
        if (extended && index != 0) return "graphMaterialSample(uv, " + std::to_string(index-1) + ")";
        return "sampleColor";
    }
    throw std::logic_error("Unknown texture source");
}

template<class Generator>
std::string generate(const Program& program, const Translation& translation,
                     const mx::FileSearchPath& searchPath, SampleSource source) {
    const bool pbr = !program.surfaceOutputs.empty();
    const auto generator = Generator::create();
    mx::GenContext context(generator);
    context.getOptions().shaderInterfaceType = mx::SHADER_INTERFACE_REDUCED;
    context.registerSourceCodeSearchPath(searchPath);
    const auto graph = mx::ShaderGraph::create(nullptr, translation.graph(), context);
    mx::ShaderStage stage(mx::Stage::PIXEL, mx::ConstSyntaxPtr(generator, &generator->getSyntax()));
    generator->emitFunctionDefinitions(*graph, context, stage);

    std::string parameters, arguments;
    for (size_t i = 0; i < program.bindings.size(); ++i) {
        if (i != 0) { parameters += ", "; arguments += ", "; }
        parameters += (program.extendedBindings ? "vec4 " : "vec3 ") + graph->getInputSocket(binding_name(i))->getVariable();
        arguments += sample_argument(source, i, program.extendedBindings);
    }

    if (pbr) {
        generator->emitLine("struct StratumPbr { float metallic; float specular; float roughness; vec3 emissive; float ao; }", stage);
        generator->emitLine("struct StratumSurfaceValues { vec3 base; StratumPbr pbr; }", stage);
    }
    const std::string result = pbr ? "StratumSurfaceValues" : "vec3";
    generator->emitLine(result + " stratumEvaluate(" + parameters + ")", stage, false);
    generator->emitScopeBegin(stage);
    generator->emitFunctionCalls(*graph, context, stage);
    const auto base = generator->getUpstreamResult(graph->getOutputSocket("base"), context);
    if (pbr) {
        std::string values;
        for (const auto& field : surfaceInputs) {
            if (!values.empty()) values += ", ";
            values += generator->getUpstreamResult(graph->getOutputSocket(field.field), context);
        }
        generator->emitLine("return StratumSurfaceValues(" + base + ", StratumPbr(" + values + "))", stage);
    } else {
        generator->emitLine("return " + base, stage);
    }
    generator->emitScopeEnd(stage);
    const std::string input = source == SampleSource::sceneVulkan
        ? (program.extendedBindings ? "vec4 sampleColor, vec2 uv" : "vec3 sampleColor") : "vec2 uv";
    std::string code = stage.getSourceCode();
    const auto evaluate = "stratumEvaluate(" + arguments + ")";
    code += "vec3 materialBaseColor(" + input + ") { return " + evaluate + (pbr ? ".base" : "") + "; }\n";
    if (pbr) code += "StratumPbr materialPbr(" + input + ") { return " + evaluate + ".pbr; }\n";
    return code;
}
} // namespace

std::string materialx_surface_source(const Program& program, ShaderTarget target, SampleSource source) {
    auto& library = standard_library();
    // MaterialX lazily updates the shared document cache while resolving NodeDefs.
    const std::lock_guard lock(library.mutex);
    const mx::ScopedFloatFormatting formatting(mx::Value::FloatFormatScientific, 8);
    const Translation translation(program, library.definitions);
    if (target == ShaderTarget::vulkan) {
        return generate<mx::VkShaderGenerator>(program, translation, library.searchPath, source);
    }
    return generate<mx::GlslShaderGenerator>(program, translation, library.searchPath, source);
}
} // namespace stratum::materials::shader

namespace stratum::materials::materialx {
namespace {
namespace mx = MaterialX;
constexpr std::array<std::pair<std::string_view, std::string_view>, 5> surfacePorts{{
    {"base_color", "Base Color"}, {"metalness", "Metallic"}, {"specular", "Specular"},
    {"specular_roughness", "Roughness"}, {"emission_color", "Emissive Color"},
}};

Json value(const mx::ValueElement& element) {
    const auto input = element.getValue();
    require(bool(input), "Missing MaterialX value");
    if (input->isA<float>()) return input->asA<float>();
    if (input->isA<mx::Color3>()) {
        const auto& rgb = input->asA<mx::Color3>();
        return Json::array({rgb[0], rgb[1], rgb[2]});
    }
    throw std::invalid_argument("Expected float or color3 on " + element.getNamePath());
}

mx::NodePtr source(const mx::InputPtr& input) {
    if (const auto output = input->getConnectedOutput()) return output->getConnectedNode();
    return input->getConnectedNode();
}

void require_one(const mx::Node& node, const char* port) {
    const auto input = node.getInput(port);
    require(input && !source(input), "Expected a constant of one in MaterialX expression");
    const auto number = value(*input);
    require(number == 1 || number == Json::array({1, 1, 1}), "Expected a constant of one in MaterialX expression");
}

class GraphReader {
public:
    GraphReader(const TextureResolver& texture, bool extended) : texture_(texture), extended_(extended) {}

    void connect_surface(const mx::InputPtr& port, std::string_view pin) {
        connect(expression_input(port), "output", pin);
    }

    void connect_occlusion(const mx::OutputPtr& output) {
        const auto node = output->getConnectedNode();
        require(bool(node), "Missing MaterialX occlusion expression");
        connect(visit(node), "output", "Ambient Occlusion");
    }

    Json finish() {
        nodes_.push_back({{"id", "output"}, {"type", "Output"}, {"x", 720}, {"y", 0}, {"value", nullptr}});
        Json graph = {{"version", extended_ ? 2 : 1}, {"nodes", std::move(nodes_)}, {"links", std::move(links_)}};
        (void)compile_graph(graph);
        return graph;
    }

private:
    void add(std::string id, std::string type, const Json& data) {
        require(nodes_.size() < 31, "MaterialX import exceeds the Stratum node limit");
        const auto i = nodes_.size();
        nodes_.push_back({{"id", std::move(id)}, {"type", std::move(type)}, {"x", 200*(i/6)},
                         {"y", 115*(i%6)}, {"value", data}});
    }

    void connect(std::string from, const std::string& to, std::string_view pin) {
        links_.push_back({{"from", std::move(from)}, {"to", to}, {"pin", pin}});
    }

    std::string expression_input(const mx::InputPtr& input) {
        require(bool(input), "Missing MaterialX expression input");
        if (const auto node = source(input)) return visit(node);
        require(!input->hasNodeName() && !input->hasNodeGraphString() && !input->hasOutputString(), "Unresolved MaterialX connection");
        const auto data = value(*input);
        std::string id;
        do { id = "literal_" + std::to_string(++literal_); } while (!used_.insert(id).second);
        add(id, data.is_array() ? "VectorParameter" : "Constant", data);
        return id;
    }

    std::string visit(const mx::NodePtr& node) {
        const auto path = node->getNamePath();
        if (const auto it = converted_.find(path); it != converted_.end()) return it->second;
        require(active_.insert(path).second, "MaterialX graph cycle");
        const auto category = node->getCategory();
        if (category == "convert") {
            const auto input = node->getInput("in");
            require(node->getType() == "color3" && input && input->getType() == "float", "Unsupported MaterialX conversion");
            const auto id = expression_input(input);
            active_.erase(path);
            return converted_.emplace(path, id).first->second;
        }

        auto id = node->getAttribute("stratum_node_id");
        if (id.empty() || id == "output" || !used_.insert(id).second) {
            do { id = "expression_" + std::to_string(++expression_); } while (!used_.insert(id).second);
        }
        if (category == "constant") {
            const auto port = node->getInput("value");
            require(port && !source(port), "Invalid MaterialX constant");
            const auto data = value(*port);
            const auto type = data.is_array() ? "VectorParameter" :
                (node->getAttribute("stratum_parameter") == "true" ? "ScalarParameter" : "Constant");
            add(id, type, data);
        } else if (category == "image" || category == "extract") {
            auto image = node;
            int channel = -1;
            if (category == "extract") {
                const auto input = node->getInput("in"), index = node->getInput("index");
                require(input && index && !source(index), "Expected a fixed MaterialX texture channel");
                const auto number = index->getValue();
                require(number && number->isA<int>(), "Expected a MaterialX channel index");
                channel = number->asA<int>();
                image = source(input);
                require(channel >= 0 && channel < 4 && image && image->getCategory() == "image" && image->getType() == "color4",
                        "Expected a channel from a MaterialX RGBA texture");
                extended_ = true;
            }
            const auto file = image->getInput("file");
            require((channel >= 0 || image->getType() == "color3") && image->getInputs().size() == 1 && file && file->getType() == "filename" &&
                    !source(file) && texture_, "Unsupported MaterialX image settings");
            const auto textureId=texture_(file->getValueString());
            if(channel<0) add(id, "TextureSample", textureId);
            else add(id, "TextureChannel", {{"texture",textureId},{"channel",std::string(1,texture_channels[channel])}});
        } else if (category == "multiply" || category == "min") {
            auto operation = node;
            if (category == "min") {
                const auto port = node->getInput("in1");
                require_one(*node, "in2");
                operation = port ? source(port) : nullptr;
                require(operation && operation->getCategory() == "add", "Only bounded MaterialX Add is supported");
            }
            add(id, category == "min" ? "Add" : "Multiply", nullptr);
            connect(expression_input(operation->getInput("in1")), id, "A");
            connect(expression_input(operation->getInput("in2")), id, "B");
        } else if (category == "subtract") {
            require_one(*node, "in1");
            add(id, "OneMinus", nullptr);
            connect(expression_input(node->getInput("in2")), id, "Input");
        } else {
            throw std::invalid_argument("Unsupported MaterialX node " + path + " (" + category + ")");
        }
        active_.erase(path);
        return converted_.emplace(path, id).first->second;
    }

    const TextureResolver& texture_;
    Json nodes_ = Json::array(), links_ = Json::array();
    std::map<std::string, std::string> converted_;
    std::set<std::string> active_, used_;
    size_t expression_=0, literal_=0;
    bool extended_;
};
}

std::string export_graph(const Json& graph, const TextureResolver& texture) {
    const auto program = shader::lower(graph);
    auto& library = shader::standard_library();
    const std::lock_guard lock(library.mutex);
    const mx::ScopedFloatFormatting formatting(mx::Value::FloatFormatScientific, 8);
    const shader::Translation translation(program, library.definitions, &texture);
    const auto& document = translation.document();
    if (program.extendedBindings) document->setAttribute("stratum_graph_version", "2");
    const auto& nodes = graph.at("nodes");
    for (size_t i = 0; i < program.code.size(); ++i) {
        const auto& id = program.code[i].node;
        const auto original = std::ranges::find_if(nodes, [&](const Json& node) { return node.at("id") == id; });
        if (original == nodes.end() || original->at("type") == "Output") continue;
        const auto& node = translation.values().at(i);
        node->setAttribute("stratum_node_id", id);
        if (original->at("type") == "ScalarParameter") node->setAttribute("stratum_parameter", "true");
    }
    const auto surface = document->addNodeInstance(library.definitions->getNodeDef("ND_standard_surface_surfaceshader"), "StratumSurface");
    surface->setConnectedOutput("base_color", translation.graph().getOutput("base"));
    for (const auto& [field, port] : std::array<std::pair<const char*, const char*>, 4>{{
        {"metallic", "metalness"}, {"specular", "specular"}, {"roughness", "specular_roughness"}, {"emissive", "emission_color"}}}) {
        if (const auto output = translation.graph().getOutput(field)) surface->setConnectedOutput(port, output);
    }
    if (surface->getInput("emission_color")) surface->setInputValue("emission", 1.f);
    document->addMaterialNode("StratumMaterial", surface);
    return mx::writeToXmlString(document);
}

Json import_graph(std::string_view xml, const TextureResolver& texture) {
    require(!xml.empty() && xml.size() <= max_document_bytes && xml.find('\0') == std::string_view::npos,
            "MaterialX XML exceeds limits or is not UTF-8 text");
    require(xml.find("<!DOCTYPE") == std::string_view::npos && xml.find("<!ENTITY") == std::string_view::npos,
            "MaterialX document type and entity declarations are unsupported");
    mx::XmlReadOptions options;
    options.upgradeVersion = false;
    options.readXIncludeFunction = [](auto&&...) { throw std::invalid_argument("MaterialX external XML includes are unsupported"); };
    const auto document = mx::createDocument();
    mx::readFromXmlString(document, std::string(xml), {}, &options);
    size_t count = 0;
    for (const auto& element : document->traverseTree()) {
        require(++count <= 384, "MaterialX document exceeds the element limit");
        require(!element->hasAttribute("fileprefix") && !element->hasAttribute("interfacename") &&
                !element->hasAttribute("colorspace") && !element->hasAttribute("namespace"),
                "MaterialX file prefixes and document bindings are unsupported");
        const auto& category = element->getCategory();
        require(category != "implementation" && category != "nodedef" && category != "xi:include",
                "MaterialX external includes and custom implementations are unsupported");
    }
    auto& library = shader::standard_library();
    const std::lock_guard lock(library.mutex);
    document->setDataLibrary(library.definitions);
    std::string validation;
    if (!document->validate(&validation)) throw std::invalid_argument("Invalid MaterialX document: " + validation.substr(0, 2048));

    mx::NodePtr surface;
    for (const auto& node : document->getNodes()) {
        if (node->getCategory() != "standard_surface") continue;
        require(!surface, "Expected a single MaterialX Standard Surface");
        surface = node;
    }
    require(bool(surface), "Missing MaterialX Standard Surface");
    GraphReader reader(texture,document->getAttribute("stratum_graph_version")=="2");
    for (const auto& port : surface->getInputs()) {
        const auto& name = port->getName();
        const auto field = std::ranges::find(surfacePorts, name, &decltype(surfacePorts)::value_type::first);
        if (field != surfacePorts.end()) reader.connect_surface(port, field->second);
        else if (name == "base" || name == "emission") require_one(*surface, name.c_str());
        else throw std::invalid_argument("Unsupported MaterialX Standard Surface input " + name);
    }
    if (const auto graph = document->getNodeGraph("NG_stratum_surface_values")) {
        if (const auto ao = graph->getOutput("ao")) reader.connect_occlusion(ao);
    }
    return reader.finish();
}
} // namespace stratum::materials::materialx
