#pragma once
#include "graph_source.hpp"
#include <shaderc/shaderc.hpp>
namespace stratum::vkpreview::graph {
inline std::vector<uint32_t> compile(std::string_view source){
    if(source.empty()||source.size()>128*1024)throw std::runtime_error("Vulkan graph source size limit");
    shaderc::Compiler compiler;
    shaderc::CompileOptions options;
    options.SetTargetEnvironment(shaderc_target_env_vulkan,shaderc_env_version_vulkan_1_1);
    options.SetOptimizationLevel(shaderc_optimization_level_performance);
    auto result=compiler.CompileGlslToSpv(source.data(),source.size(),shaderc_fragment_shader,"stratum-material.frag",options);
    if(result.GetCompilationStatus()!=shaderc_compilation_status_success)throw std::runtime_error("Vulkan graph shaderc: "+result.GetErrorMessage().substr(0,2048));
    std::vector<uint32_t> words(result.cbegin(),result.cend());
    if(words.size()<5||words.size()>256*1024||words[0]!=0x07230203u)throw std::runtime_error("Invalid generated SPIR-V");
    return words;
}
}
