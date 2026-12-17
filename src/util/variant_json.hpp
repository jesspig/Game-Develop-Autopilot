#ifndef GDA_VARIANT_JSON_HPP
#define GDA_VARIANT_JSON_HPP

#include <godot_cpp/variant/variant.hpp>
#include "util/json_value.hpp"

namespace game_develop_autopilot {

bool node_ref_path_is_safe(const std::string &path);

struct VariantJson {
  static game_develop_autopilot::util::JsonValue serialize(const godot::Variant &v);
  static godot::Variant deserialize(const game_develop_autopilot::util::JsonValue &j,
                                    const std::string &type_hint = "");
  static godot::Variant deserialize_strict(const game_develop_autopilot::util::JsonValue &j,
                                           const std::string &type_hint);
};

} // namespace game_develop_autopilot

#endif
