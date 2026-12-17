#ifndef GDA_NAV_OPS_HPP
#define GDA_NAV_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace nav_ops {

game_develop_autopilot::util::JsonValue handle_2d_map_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_region_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_path_query(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_agent_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_agent_set_target(const game_develop_autopilot::util::JsonValue &args);

game_develop_autopilot::util::JsonValue handle_3d_map_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_region_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_path_query(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_path_query_segment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_agent_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_agent_set_velocity(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_agent_get_next_path(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_map_set_cell_size(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_region_set_nav_mesh(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_obstacle_create(const game_develop_autopilot::util::JsonValue &args);

game_develop_autopilot::util::JsonValue handle_nav_query(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bake_navigation_mesh(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_astar_path(const game_develop_autopilot::util::JsonValue &args);

} // namespace nav_ops
} // namespace game_develop_autopilot

#endif
