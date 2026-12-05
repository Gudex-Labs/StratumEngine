#pragma once
#include <stratum/material_asset.hpp>

#include <functional>

namespace stratum::materials::materialx {
inline constexpr size_t max_document_bytes=65536;
// Maps stable Stratum IDs to project-local filenames on export, and filenames to IDs on import.
using TextureResolver=std::function<std::string(std::string_view)>;
std::string export_graph(const Json& graph,const TextureResolver& texture);
Json import_graph(std::string_view xml,const TextureResolver& texture);
}
