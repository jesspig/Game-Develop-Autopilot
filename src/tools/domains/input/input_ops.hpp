#ifndef GDA_INPUT_OPS_HPP
#define GDA_INPUT_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace input_ops {

game_develop_autopilot::util::JsonValue handle_get_input_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_input_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_input_key(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_input_gamepad(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_action_press(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_action_release(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_is_action_pressed(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_is_action_just_pressed(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_key_press(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_key_release(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_move(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_button_press(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_button_release(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_gamepad_vibration_start(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_gamepad_vibration_stop(const game_develop_autopilot::util::JsonValue &args);

} // namespace input_ops
} // namespace game_develop_autopilot
#endif
