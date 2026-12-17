#ifndef GDA_SPRITEFRAMES_OPS_HPP
#define GDA_SPRITEFRAMES_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace spriteframes_ops {

game_develop_autopilot::util::JsonValue handle_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_add_animation(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_add_frame(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_spriteframes(const game_develop_autopilot::util::JsonValue &args);

} // namespace spriteframes_ops
} // namespace game_develop_autopilot

#endif
