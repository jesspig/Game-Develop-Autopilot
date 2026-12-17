#ifndef GDA_INPUT_CLICK_OPS_HPP
#define GDA_INPUT_CLICK_OPS_HPP

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include "util/json_value.hpp"
#include <string>

namespace game_develop_autopilot {
namespace input_click_ops {

godot::Key parse_key_name(const std::string &key_str);
godot::MouseButton parse_mouse_button_name(const std::string &button_str);
bool warp_to(godot::Vector2 pos);
bool inject_mouse_motion(godot::Vector2 pos, godot::Vector2 relative,
                         int window_id = 0);
bool inject_mouse_button(godot::Vector2 pos, godot::MouseButton button,
                         bool pressed, int window_id = 0);
bool inject_wheel(godot::Vector2 pos, godot::MouseButton wheel, int amount,
                  int window_id = 0);
bool inject_key(godot::Key key, bool pressed, bool ctrl, bool shift, bool alt,
                int window_id = 0);
game_develop_autopilot::util::JsonValue handle_input_mouse(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_input_text(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_click_mouse(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_scroll_mouse(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_drag_mouse(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_type_text(const game_develop_autopilot::util::JsonValue &args);

} // namespace input_click_ops
} // namespace game_develop_autopilot

#endif
