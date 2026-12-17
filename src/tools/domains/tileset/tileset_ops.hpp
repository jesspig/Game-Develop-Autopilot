#ifndef GDA_TILESET_OPS_HPP
#define GDA_TILESET_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace tileset_ops {

game_develop_autopilot::util::JsonValue handle_add_atlas_source(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_add_physics_layer(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_tile_collision(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_tileset(const game_develop_autopilot::util::JsonValue &args);

} // namespace tileset_ops
} // namespace game_develop_autopilot

#endif
