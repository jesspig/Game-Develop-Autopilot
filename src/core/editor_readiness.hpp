#ifndef GDA_EDITOR_READINESS_HPP
#define GDA_EDITOR_READINESS_HPP

#include <cstdint>
#include "util/json_value.hpp"

namespace game_develop_autopilot {

constexpr int64_t kEditorStartupWindowMs = 5000;

bool is_import_in_progress();

game_develop_autopilot::util::JsonValue busy_error();

void note_editor_startup();

int64_t editor_startup_elapsed_ms();

inline bool is_startup_window(bool has_edited_root, int64_t startup_elapsed_ms) {
  return !has_edited_root && startup_elapsed_ms >= 0 &&
         startup_elapsed_ms < kEditorStartupWindowMs;
}

bool editor_in_startup_window();

game_develop_autopilot::util::JsonValue startup_in_progress_error();

inline game_develop_autopilot::util::JsonValue startup_gated_error(bool in_startup_window,
                                          const game_develop_autopilot::util::JsonValue &normal_error) {
  return in_startup_window ? startup_in_progress_error() : normal_error;
}

} // namespace game_develop_autopilot

#endif
