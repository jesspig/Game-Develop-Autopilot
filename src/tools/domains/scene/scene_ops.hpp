#ifndef GDA_SCENE_OPS_HPP
#define GDA_SCENE_OPS_HPP

#include "util/json_value.hpp"

#include <godot_cpp/classes/node.hpp>

#include <string>

namespace game_develop_autopilot {
namespace scene_ops {

std::string scene_relative_path(godot::Node *node, godot::Node *scene_root);

game_develop_autopilot::util::JsonValue handle_create_scene_node(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_edit_scene_node(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_pack_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_scene_camera(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_delete(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_rename(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_reparent(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_instance(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_tree(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_node_screen_rect(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_snapshot(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_path_node(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_advance_path_follow(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_focus_camera_on_node(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_camera_params(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_camera_view_rect(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_camera_projection(const game_develop_autopilot::util::JsonValue &args);

} // namespace scene_ops
} // namespace game_develop_autopilot

#endif
