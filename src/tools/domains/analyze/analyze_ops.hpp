#ifndef GDA_ANALYZE_OPS_HPP
#define GDA_ANALYZE_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace analyze_ops {

game_develop_autopilot::util::JsonValue handle_analyze_project(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_validate_scene_file(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_find_unused_resources(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_trace_signal_flow(const game_develop_autopilot::util::JsonValue &args);

} // namespace analyze_ops
} // namespace game_develop_autopilot

#endif
