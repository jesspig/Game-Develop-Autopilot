#ifndef GDA_CSHARP_BRIDGE_OPS_HPP
#define GDA_CSHARP_BRIDGE_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace csharp_bridge_ops {

game_develop_autopilot::util::JsonValue handle_csharp_get(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_call(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_subscribe(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_unsubscribe(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_list(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_member(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_csharp_event(const game_develop_autopilot::util::JsonValue &args);

} // namespace csharp_bridge_ops
} // namespace game_develop_autopilot

#endif
