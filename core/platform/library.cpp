#include "library.hpp"

#include <Windows.h>
#include <algorithm>
#include <cstring>
#include <system_error>

namespace stratum::detail {
namespace {
bool ascii_alnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

[[noreturn]] void loader_error(const fs::path& path, const char* operation) {
    const auto error = GetLastError();
    throw std::system_error(static_cast<int>(error), std::system_category(),
                            std::string(operation) + " " + utf8(path));
}
}

bool valid_library_name(std::string_view name) {
    if (name.size() < 5 || name.size() > 128 || !name.ends_with(".dll")) return false;
    const auto stem = name.substr(0, name.size() - 4);
    if (!ascii_alnum(stem.front()) || !std::ranges::all_of(stem, [](char c) {
        return ascii_alnum(c) || c == '_' || c == '-';
    })) return false;

    std::string upper(stem);
    for (auto& c : upper) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL") return false;
    return !(upper.size() == 4 && (upper.starts_with("COM") || upper.starts_with("LPT")) &&
             upper.back() >= '0' && upper.back() <= '9');
}

fs::path trusted_file(const fs::path& root, const fs::path& name) {
    if (!root.is_absolute() || name.empty() || name != name.filename() || name == "." || name == "..") {
        throw std::runtime_error("Path is not a direct child of module root");
    }
    const auto candidate = root / name;
    const auto attributes = GetFileAttributesW(candidate.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) loader_error(candidate, "Cannot access module file");
    if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) {
        throw std::runtime_error("Module files must be regular, non-reparse files: " + utf8(name));
    }
    const auto resolved = fs::canonical(candidate);
    if (!fs::equivalent(resolved.parent_path(), root) || !fs::is_regular_file(resolved)) {
        throw std::runtime_error("Module file escapes trusted root: " + utf8(name));
    }
    return resolved;
}

Library::~Library() { close(); }

void Library::open(const fs::path& root, const fs::path& file) {
    if (handle_ || !valid_library_name(utf8(file))) throw std::runtime_error("Invalid module DLL name");
    const auto path = trusted_file(root, file);
    // Both paths are deliberate: sibling dependencies, and Windows system DLLs.
    handle_ = LoadLibraryExW(path.c_str(), nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!handle_) loader_error(path, "LoadLibraryExW");
}

StratumQueryModuleFn Library::query() const {
    const auto proc = GetProcAddress(static_cast<HMODULE>(handle_), STRATUM_QUERY_SYMBOL);
    if (!proc) throw std::runtime_error("Missing entry point " STRATUM_QUERY_SYMBOL);
    // FARPROC is the Windows API's untyped function pointer. The named export defines its signature.
    static_assert(sizeof(proc) == sizeof(StratumQueryModuleFn));
    StratumQueryModuleFn typed{};
    std::memcpy(&typed, &proc, sizeof(typed));
    return typed;
}

void Library::close() noexcept {
    if (handle_) {
        FreeLibrary(static_cast<HMODULE>(handle_));
        handle_ = nullptr;
    }
}
}
