#ifndef GDA_DEBUG_OPS_HPP
#define GDA_DEBUG_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace debug_ops {

game_develop_autopilot::util::JsonValue handle_print(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_print_stack(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_physics_fps(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_collision_debug(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_navigation_debug(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_performance_debug(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_all_monitors(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_remove_custom_monitor(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_custom_monitor(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_visuals(const game_develop_autopilot::util::JsonValue &args);

} // namespace debug_ops
} // namespace game_develop_autopilot
#endif
