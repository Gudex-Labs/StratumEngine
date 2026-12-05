#pragma once
#include <stratum/brush.hpp>
#include <json.hpp>

namespace stratum::world {
nlohmann::json validate_brush(const nlohmann::json&);
nlohmann::json validate_surface(const nlohmann::json&);
brush::Solid generate_brush(const nlohmann::json&);
}
