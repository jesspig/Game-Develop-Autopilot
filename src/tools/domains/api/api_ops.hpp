#ifndef GODOT_AUTOPILOT_API_OPS_HPP
#define GODOT_AUTOPILOT_API_OPS_HPP

#include "util/json_value.hpp"

namespace godot_autopilot {
namespace api_ops {

godot_autopilot::util::JsonValue handle_call(const godot_autopilot::util::JsonValue &args);
godot_autopilot::util::JsonValue handle_list(const godot_autopilot::util::JsonValue &args);

} // namespace api_ops
} // namespace godot_autopilot

#endif
