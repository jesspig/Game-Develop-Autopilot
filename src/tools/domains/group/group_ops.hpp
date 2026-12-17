#ifndef GDA_GROUP_OPS_HPP
#define GDA_GROUP_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace group_ops {

game_develop_autopilot::util::JsonValue handle_node_group(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_add_node_to_group(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_remove_node_from_group(const game_develop_autopilot::util::JsonValue &args);

} // namespace group_ops
} // namespace game_develop_autopilot

#endif
