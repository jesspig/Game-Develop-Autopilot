#ifndef GDA_PROPERTY_OPS_HPP
#define GDA_PROPERTY_OPS_HPP

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>
#include "util/json_value.hpp"
#include <string>
#include <vector>

namespace game_develop_autopilot {
namespace property_ops {

struct InlineResourceBuild {
  bool active = false;
  bool has_error = false;
  game_develop_autopilot::util::JsonValue error =
      game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
  godot::Variant value;
  std::string type;
};

godot::Node *find_edited_scene_root();

struct PropertyPathResolution {
  godot::Node *node = nullptr;
  std::string hint;
};

PropertyPathResolution resolve_property_path_detail(const std::string &path_str);

std::string property_node_not_found_message(const std::string &path_str,
                                            const std::string &hint);

InlineResourceBuild
build_inline_resource_value(const godot::Dictionary &prop_info,
                            const game_develop_autopilot::util::JsonValue &raw_value,
                            const std::string &node_property,
                            const std::string &path_str, int depth);

std::vector<std::string> find_property_family(godot::Object *object,
                                              const std::string &prefix,
                                              size_t limit = 16);

game_develop_autopilot::util::JsonValue handle_get(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_batch(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_transform(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_list(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_signal_connect(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_signal_disconnect(const game_develop_autopilot::util::JsonValue &args);

} // namespace property_ops
} // namespace game_develop_autopilot

#endif
