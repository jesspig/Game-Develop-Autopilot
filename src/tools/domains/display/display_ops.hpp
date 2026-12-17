#ifndef GDA_DISPLAY_OPS_HPP
#define GDA_DISPLAY_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace display_ops {

game_develop_autopilot::util::JsonValue handle_clipboard_get(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_clipboard_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_dialog_show(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_get_position(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_set_mode(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_warp(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_screen_capture(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_screen_get_count(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_screen_get_dpi(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_screen_get_position(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_screen_get_refresh_rate(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_screen_get_size(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_get_voices(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_speak(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_stop(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_pause(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_resume(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_is_speaking(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_delete(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_get_rect(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_popup(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_popup_centered(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_transient(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_exclusive(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_unparent_when_invisible(
    const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_close(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_move_to_foreground(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_request_attention(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_flag(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_mode(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_position(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_size(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_set_title(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_info_get(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_window_control(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mouse_control(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_tts_control(const game_develop_autopilot::util::JsonValue &args);

} // namespace display_ops
} // namespace game_develop_autopilot

#endif
