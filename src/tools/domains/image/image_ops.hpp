#ifndef GDA_IMAGE_OPS_HPP
#define GDA_IMAGE_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace image_ops {

game_develop_autopilot::util::JsonValue handle_edit_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_pixel_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_save_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_texture_gen_action(const game_develop_autopilot::util::JsonValue &args);

} // namespace image_ops
} // namespace game_develop_autopilot

#endif
