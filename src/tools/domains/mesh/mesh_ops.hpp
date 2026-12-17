#ifndef GDA_MESH_OPS_HPP
#define GDA_MESH_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace mesh_ops {

game_develop_autopilot::util::JsonValue handle_surface_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_inspect_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_multimesh_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_multimesh_instance_action(const game_develop_autopilot::util::JsonValue &args);

} // namespace mesh_ops
} // namespace game_develop_autopilot

#endif
