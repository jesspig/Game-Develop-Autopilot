#ifndef GDA_SCENE_TREE_OPS_HPP
#define GDA_SCENE_TREE_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace scene_tree_ops {

game_develop_autopilot::util::JsonValue handle_game_scene_tree(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_call_group(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_timer(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_nodes_in_group(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_is_paused(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_notify_group(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_reload_current_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_debug_collisions(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_pause(const game_develop_autopilot::util::JsonValue &args);

} // namespace scene_tree_ops
} // namespace game_develop_autopilot

#endif
