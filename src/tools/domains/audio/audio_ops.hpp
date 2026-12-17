#ifndef GDA_AUDIO_OPS_HPP
#define GDA_AUDIO_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace audio_ops {

game_develop_autopilot::util::JsonValue handle_audio_bus(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_audio_player(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_audio_device(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_audio_capture(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_metrics(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_input_status(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_get_layout(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_set_layout(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_set_volume(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_set_mute(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_set_bypass(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_effect_add(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_effect_remove(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stream_play(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stream_stop(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stream_set_volume(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stream_set_pitch(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stream_get_playback_position(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stream_seek(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_bus_set_solo(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_output_device_list(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_output_device(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_input_device(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_start_input_capture(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stop_input_capture(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_wav(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_input_devices(const game_develop_autopilot::util::JsonValue &args);

} // namespace audio_ops
} // namespace game_develop_autopilot

#endif
