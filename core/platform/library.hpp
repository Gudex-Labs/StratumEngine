#pragma once

#include <stratum/core/foundation.hpp>

namespace stratum::detail {
fs::path trusted_file(const fs::path& root, const fs::path& name);
bool valid_library_name(std::string_view name);

class Library {
public:
    Library() = default;
    ~Library();
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;
    void open(const fs::path& root, const fs::path& file);
    StratumQueryModuleFn query() const;
    void close() noexcept;

private:
    void* handle_{};
};
}
