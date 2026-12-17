#ifndef GDA_CONFIG_OPS_HPP
#define GDA_CONFIG_OPS_HPP

#include "util/json_value.hpp"
#include <string>

namespace game_develop_autopilot {
namespace config_ops {

bool setting_key_is_protected(const std::string &key);

game_develop_autopilot::util::JsonValue handle_get_project_settings(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_project_settings(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_editor_settings(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_editor_settings(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_engine_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_engine_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_autoloads(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_autoloads(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_project_settings_get(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_project_settings_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_project_settings_has(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_project_settings_save(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_engine_get_version(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_engine_get_fps(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_engine_get_frames_drawn(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_engine_set_time_scale(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_engine_get_time_scale(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_engine_set_max_fps(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_settings_get(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_settings_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_settings_has(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_autoload_list(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_autoload_add(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_autoload_remove(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_autoload_move(const game_develop_autopilot::util::JsonValue &args);

} // namespace config_ops
} // namespace game_develop_autopilot
#endif
