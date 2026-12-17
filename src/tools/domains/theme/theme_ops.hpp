#ifndef GDA_THEME_OPS_HPP
#define GDA_THEME_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace theme_ops {

bool parse_color_channels(const game_develop_autopilot::util::JsonValue &val,
                          double (&channels)[4],
                          std::string &out_error);

game_develop_autopilot::util::JsonValue handle_create_theme_resource(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_theme_color(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_theme_constant(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_theme_font_size(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_theme_stylebox_flat(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_theme_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_apply_theme_to_control(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_control_anchor_preset(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_control_layout(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_theme_item_bundle(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_theme(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_update_control_layout(const game_develop_autopilot::util::JsonValue &args);

} // namespace theme_ops
} // namespace game_develop_autopilot

#endif
