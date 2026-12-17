#ifndef GDA_TEXT_OPS_HPP
#define GDA_TEXT_OPS_HPP

#include "util/json_value.hpp"

#include <string>
#include <vector>

namespace game_develop_autopilot {
namespace resource_fs {
struct TextWriteResult;
}

namespace text_ops {

struct CSharpClassInfo {
  bool found = false;
  std::string name;
  bool is_partial = false;
  std::string base;
};

std::vector<CSharpClassInfo> parse_csharp_classes(const std::string &source);

game_develop_autopilot::util::JsonValue script_load_diagnostics(bool loaded, bool instantiable);

game_develop_autopilot::util::JsonValue file_write_failure_json(
    const std::string &path, const std::string &mode,
    const resource_fs::TextWriteResult &result);

game_develop_autopilot::util::JsonValue handle_create_font(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_shaped_text(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_font_set_antialiasing(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_font_set_data(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_font_set_hinting(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_get_system_font_path(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_has_feature(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_is_locale_right_to_left(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_shaped_text_add_string(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_shaped_text_get_size(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_font(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_shaped_text(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_text_query(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_file_write(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_create_csharp_script(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_file_read(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_find_in_files(const game_develop_autopilot::util::JsonValue &args);

} // namespace text_ops
} // namespace game_develop_autopilot

#endif
