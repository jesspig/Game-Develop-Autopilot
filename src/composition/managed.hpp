#pragma once

#include <vector>
#include <godot_cpp/variant/variant.hpp>

#include "util/json_value.hpp"

namespace game_develop_autopilot::composition {

util::JsonValue managed(const util::JsonValue &step, std::vector<godot::Variant> &keep_alive);

}
