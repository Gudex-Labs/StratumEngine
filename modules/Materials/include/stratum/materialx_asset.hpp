#pragma once
#include <json.hpp>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace stratum::materials::mxasset {
using Json=nlohmann::json;
// Native MaterialX document, no Stratum graph schema or shader expressions.
// The service owns one immutable upstream standard library per instance.
class Library {
public:
    explicit Library(const std::filesystem::path& resourceRoot);
    ~Library();
    Library(const Library&)=delete;
    Library& operator=(const Library&)=delete;
    std::string create(std::string_view baseColorTexture={}) const;
    // Canonical XML and project-local texture IDs, never resolved filesystem paths.
    Json inspect(std::string_view xml) const;
    Json catalog(unsigned offset,unsigned count) const;
    // ShaderGen output and upstream shader-port metadata, not a GPU pipeline.
    Json generate(std::string_view xml) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
inline constexpr size_t max_document_bytes=12000;
}
