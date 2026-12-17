#ifndef GDA_ANIMATION_OPS_HPP
#define GDA_ANIMATION_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace animation_ops {

game_develop_autopilot::util::JsonValue handle_create_player(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_animation(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_remove_animation(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_list(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_track(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_insert_keyframe(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_track_bundle(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_remove_track(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_runtime(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tree(const game_develop_autopilot::util::JsonValue &args);

} // namespace animation_ops
} // namespace game_develop_autopilot

#endif
