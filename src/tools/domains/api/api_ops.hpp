#ifndef GDA_API_OPS_HPP
#define GDA_API_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace api_ops {

game_develop_autopilot::util::JsonValue handle_call(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_list(const game_develop_autopilot::util::JsonValue &args);

} // namespace api_ops
} // namespace game_develop_autopilot

#endif
