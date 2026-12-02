#include "json.hpp"
#include "../platform/library.hpp"

#include <charconv>
#include <map>

namespace stratum {
namespace {
bool lower(char c) { return c >= 'a' && c <= 'z'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
}

bool valid_id(std::string_view id) {
    if (id.empty() || id.size() > 128) return false;
    bool segment_start = true;
    for (const char c : id) {
        if (segment_start) {
            if (!lower(c)) return false;
            segment_start = false;
        } else if (c == '.') segment_start = true;
        else if (!lower(c) && !digit(c) && c != '-' && c != '_') return false;
    }
    return !segment_start;
}

bool valid_version(std::string_view version) {
    for (int i = 0; i < 3; ++i) {
        const auto dot = version.find('.');
        if ((i < 2) != (dot != version.npos)) return false;
        const auto part = version.substr(0, dot);
        if (part.empty() || (part.size() > 1 && part.front() == '0')) return false;
        uint32_t component{};
        const auto [end, ec] = std::from_chars(part.data(), part.data() + part.size(), component);
        if (ec != std::errc{} || end != part.data() + part.size()) return false;
        if (i < 2) version.remove_prefix(dot + 1);
    }
    return true;
}

namespace {
using namespace detail;

std::string get_id(const Json& data) {
    const auto id = string(data.at("id"), "id");
    if (!valid_id(id)) throw std::runtime_error("Invalid ID " + id);
    return id;
}

std::string get_version(const Json& data) {
    const auto version = string(data.at("version"), "version");
    if (!valid_version(version)) throw std::runtime_error("Invalid exact version " + version);
    return version;
}

Manifest read_manifest(const fs::path& file) {
    try {
        const auto data = read_json(file);
        keys(data, {"schema", "id", "version", "abi", "library", "profiles", "dependencies", "provides"});
        natural(data.at("schema"), "schema", 1, 1);

        Manifest result{};
        result.id = get_id(data);
        result.version = get_version(data);
        result.abi = static_cast<uint32_t>(natural(data.at("abi"), "abi", 1, UINT32_MAX));
        const auto library = string(data.at("library"), "library");
        if (!valid_library_name(library)) throw std::runtime_error("Invalid DLL filename " + library);
        result.library = from_utf8(library);

        for (const auto& row : array(data.at("profiles"), "profiles")) {
            const auto profile = parse_profile(string(row, "profile"));
            if (std::ranges::find(result.profiles, profile) != result.profiles.end()) {
                throw std::runtime_error("Duplicate profile");
            }
            result.profiles.push_back(profile);
        }
        if (result.profiles.empty()) throw std::runtime_error("No profiles");

        std::set<std::string> dependencies;
        for (const auto& row : array(data.at("dependencies"), "dependencies")) {
            keys(row, {"id", "version", "required"});
            auto id = get_id(row);
            if (!dependencies.insert(id).second) throw std::runtime_error("Duplicate dependency " + id);
            result.dependencies.push_back({std::move(id), get_version(row), row.at("required").get<bool>()});
        }
        std::ranges::sort(result.dependencies, {}, &Dependency::id);

        for (const auto& row : array(data.at("provides"), "provides")) {
            keys(row, {"id", "version"});
            ServiceDeclaration service{get_id(row),
                static_cast<uint32_t>(natural(row.at("version"), "version", 1, UINT32_MAX))};
            if (std::ranges::find(result.provides, service) != result.provides.end()) {
                throw std::runtime_error("Duplicate service " + service.id);
            }
            result.provides.push_back(std::move(service));
        }
        return result;
    } catch (const std::exception& error) {
        throw std::runtime_error("Manifest " + utf8(file.filename()) + ": " + error.what());
    }
}
}

std::vector<Manifest> load_plan(const fs::path& directory, Profile profile) {
    if (!directory.is_absolute()) throw std::runtime_error("Module root must be absolute");
    const auto root = fs::canonical(directory);
    if (!fs::is_directory(root)) throw std::runtime_error("Module root is not a directory");

    std::vector<fs::path> files;
    for (const auto& candidate : fs::directory_iterator(root)) {
        const auto leaf = candidate.path().filename();
        if (leaf.native().ends_with(L".module.json")) files.push_back(leaf);
        if (files.size() > 512) throw std::runtime_error("Module manifest limit (512) exceeded");
    }
    std::ranges::sort(files);

    std::map<std::string, Manifest> active;
    std::set<std::pair<std::string, uint32_t>> services;
    std::set<std::string> ids;
    std::set<std::string> dlls;
    for (const auto& file : files) {
        auto descriptor = read_manifest(trusted_file(root, file));
        if (!ids.insert(descriptor.id).second) throw std::runtime_error("Duplicate module ID " + descriptor.id);
        auto dll = utf8(descriptor.library);
        for (auto& c : dll) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (!dlls.insert(dll).second) throw std::runtime_error("Duplicate module DLL " + dll);
        if (std::ranges::find(descriptor.profiles, profile) == descriptor.profiles.end()) continue;
        if (descriptor.abi != STRATUM_ABI_VERSION) {
            throw std::runtime_error("Manifest ABI mismatch for " + descriptor.id);
        }
        trusted_file(root, descriptor.library);
        for (const auto& service : descriptor.provides) {
            if (!services.emplace(service.id, service.version).second) {
                throw std::runtime_error("Declared service conflict: " + service.id);
            }
        }
        auto id = descriptor.id;
        active.emplace(std::move(id), std::move(descriptor));
    }

    enum class Mark { visiting, done };
    std::map<std::string, Mark> marks;
    std::vector<Manifest> sorted;
    std::vector<std::string> stack;
    const auto visit = [&](const auto& recurse, const Manifest& manifest) -> void {
        const auto it = marks.find(manifest.id);
        if (it != marks.end()) {
            if (it->second == Mark::done) return;
            std::string chain;
            for (const auto& id : stack) chain += id + " -> ";
            throw std::runtime_error("Dependency cycle: " + chain + manifest.id);
        }
        marks.emplace(manifest.id, Mark::visiting);
        stack.push_back(manifest.id);
        for (const auto& dep : manifest.dependencies) {
            const auto target = active.find(dep.id);
            if (target == active.end()) {
                if (dep.required) throw std::runtime_error(manifest.id + ": missing dependency " + dep.id);
                continue;
            }
            if (target->second.version != dep.version) {
                throw std::runtime_error(manifest.id + ": version mismatch for " + dep.id +
                                         ", expected " + dep.version + ", found " + target->second.version);
            }
            recurse(recurse, target->second);
        }
        stack.pop_back();
        marks.at(manifest.id) = Mark::done;
        sorted.push_back(manifest);
    };
    for (const auto& [id, manifest] : active) visit(visit, manifest);
    return sorted;
}
}
