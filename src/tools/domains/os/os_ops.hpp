#ifndef GDA_OS_OPS_HPP
#define GDA_OS_OPS_HPP

#include <cstdint>
#include "util/json_value.hpp"
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace game_develop_autopilot {
namespace os_ops {

game_develop_autopilot::util::JsonValue handle_os_process(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_environment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_time(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_system_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_has_environment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_alert(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_create_process(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_execute(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_datetime(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_environment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_locale(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_system_fonts(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_system_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_unique_id(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_unix_time(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_get_user_data_dir(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_kill(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_process_status(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_process_exit_code(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_process_is_running(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_memory_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_static_memory(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_video_adapter(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_cmdline_args(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_move_to_trash(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_set_environment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_shell_open(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue wait_os_process(int64_t wait_id, int64_t timeout_ms);
int64_t start_csharp_build(const godot::String &path,
                           const godot::PackedStringArray &build_args);

} // namespace os_ops
} // namespace game_develop_autopilot
#endif
