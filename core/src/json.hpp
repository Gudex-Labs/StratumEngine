#pragma once

#include <stratum/core/foundation.hpp>
#include <json.hpp>

#include <algorithm>
#include <set>

namespace stratum::detail {
using Json = nlohmann::json;

inline Json read_json(const fs::path& path) {
    std::vector<std::set<std::string>> keys;
    const auto strict = [&](int depth, Json::parse_event_t event, Json& value) {
        if (depth > 32) throw std::runtime_error("JSON nesting limit exceeded");
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        if (event == Json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) {
            throw std::runtime_error("Duplicate JSON key " + value.get<std::string>());
        }
        return true;
    };
    return Json::parse(read_text(path), strict);
}

inline void keys(const Json& value, std::initializer_list<std::string_view> allowed) {
    if (!value.is_object()) throw std::runtime_error("Expected JSON object");
    for (const auto& [key, field] : value.items()) {
        if (std::ranges::find(allowed, key) == allowed.end()) {
            throw std::runtime_error("Unknown field " + key);
        }
    }
}

inline uint64_t natural(const Json& value, std::string_view field, uint64_t min, uint64_t max) {
    if (!value.is_number_unsigned()) {
        throw std::runtime_error(std::string(field) + " must be an unsigned integer");
    }
    const auto number = value.get<uint64_t>();
    if (number < min || number > max) {
        throw std::runtime_error(std::string(field) + " is out of range");
    }
    return number;
}

inline const Json& array(const Json& value, std::string_view field) {
    if (!value.is_array()) throw std::runtime_error(std::string(field) + " must be an array");
    return value;
}

inline std::string string(const Json& value, std::string_view field) {
    const auto text = value.get<std::string>();
    if (text.empty() || text.find('\0') != text.npos) {
        throw std::runtime_error(std::string(field) + " must be a nonempty text value");
    }
    return text;
}
}
