#ifndef GDA_TWEEN_OPS_HPP
#define GDA_TWEEN_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace tween_ops {

game_develop_autopilot::util::JsonValue handle_create_game_tween(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_control_game_tween(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_game_tween_bundle(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_game_tween_list(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tween_editor_property(const game_develop_autopilot::util::JsonValue &args);

} // namespace tween_ops
} // namespace game_develop_autopilot

#endif
