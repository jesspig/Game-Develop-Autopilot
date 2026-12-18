#pragma once

#include <vector>
#include <godot_cpp/variant/variant.hpp>

#include "util/json_value.hpp"

namespace game_develop_autopilot::composition {

util::JsonValue reflect(const util::JsonValue &step, std::vector<godot::Variant> &keep_alive);

namespace reflection_detail {

util::JsonValue encode(const godot::Variant &value, std::vector<godot::Variant> &keep_alive, int depth = 0);
godot::Variant decode(const util::JsonValue &input, godot::Variant::Type type, const std::string &hint = {});
godot::Variant decode_member(const util::JsonValue &input, const godot::Dictionary &info, const std::string &hint = {});
void check_access(godot::Object *object, const std::string &name, bool write);

}

}
