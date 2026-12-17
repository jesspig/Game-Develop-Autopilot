#ifndef GDA_EDITOR_UI_ACTIONS_HPP
#define GDA_EDITOR_UI_ACTIONS_HPP

#include <godot_cpp/classes/global_constants.hpp>
#include "util/json_value.hpp"
#include <string>

namespace game_develop_autopilot {
namespace editor_ui_actions {

godot::Key parse_function_key(const std::string &key_lower);
game_develop_autopilot::util::JsonValue handle_click_editor_element(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_type_editor_element_text(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_run_editor_shortcut(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_ui_action(const game_develop_autopilot::util::JsonValue &args);

} // namespace editor_ui_actions
} // namespace game_develop_autopilot

#endif
