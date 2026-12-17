#ifndef GDA_TOOL_PIPELINE_HPP
#define GDA_TOOL_PIPELINE_HPP

#include "util/json_value.hpp"

#include <tools/base/tool_spec.hpp>

namespace game_develop_autopilot {
namespace pipeline {

game_develop_autopilot::util::JsonValue run_post(const ToolSpec &spec, const game_develop_autopilot::util::JsonValue &args,
                        game_develop_autopilot::util::JsonValue result);

} // namespace pipeline
} // namespace game_develop_autopilot

#endif
