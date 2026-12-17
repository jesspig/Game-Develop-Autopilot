#ifndef GDA_FILE_DIR_OPS_HPP
#define GDA_FILE_DIR_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace file_dir_ops {

game_develop_autopilot::util::JsonValue handle_os_file_text(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_file_write(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_os_file_manager(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_list_directory(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_file_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_copy_file_generic(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_ensure_directory(const game_develop_autopilot::util::JsonValue &args);

} // namespace file_dir_ops
} // namespace game_develop_autopilot

#endif
