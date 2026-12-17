#ifndef GDA_EDITOR_OPS_HPP
#define GDA_EDITOR_OPS_HPP

#include <cstdint>
#include "util/json_value.hpp"
#include <string>

namespace game_develop_autopilot {
namespace editor_ops {

game_develop_autopilot::util::JsonValue handle_get_selection(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_selection(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_edited_scene_root(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_save_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_save_all_scenes(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_reload_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_undo_redo_start(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_undo_redo_commit(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_undo_redo_add_do(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_undo_redo_add_undo(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_file_system_get_resources(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_file_system_scan(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_main_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_play_current_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_stop_playing(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_resource_filesystem(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_set_plugin_enabled(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_new_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_open_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_close_scene(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_save_scene_as(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_verify_scene_saved(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_build_csharp_assembly(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_dotnet_environment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_files(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_scene_control(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_save(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_selection_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_undo(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_script_editor(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_session(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_inspect(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_files_panel(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_info(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_editor_config(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue wait_scene_switch(int64_t watch_id, int64_t timeout_ms);
game_develop_autopilot::util::JsonValue wait_csharp_build(const game_develop_autopilot::util::JsonValue &wait_ctx,
                                 int64_t timeout_ms);
bool save_receipt_flag(const game_develop_autopilot::util::JsonValue &args, const char *name);
std::string hash_hex(uint64_t value);

} // namespace editor_ops
} // namespace game_develop_autopilot
#endif
