#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <limits>
#include <cstdint>
#include <string>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/editor_dock.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/rich_text_label.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/observability/log_record.hpp"
#include "core/observability/operation_log.hpp"

namespace game_develop_autopilot {

class GdaLogDock : public godot::EditorDock {
  GDCLASS(GdaLogDock, godot::EditorDock)

  enum ViewMode {
    kViewAll = 0,
    kViewPluginOperations = 1,
    kViewCliOperations = 2,
    kViewEditorOutput = 3,
    kViewDebugger = 4
  };

  godot::RichTextLabel *log_display;
  godot::LineEdit *search_box;
  godot::Button *filter_buttons[4];
  godot::Button *source_buttons[4];
  godot::OptionButton *view_selector;
  godot::Button *clear_button;
  godot::Button *collapse_button;
  godot::Button *detail_button;
  godot::Button *open_logs_button;

  struct ThemeCache {
    godot::Color error_color;
    godot::Color warning_color;
    godot::Color info_color;
    godot::Color debug_color;
  };
  ThemeCache theme_cache;

  bool collapse = false;
  bool source_enabled[4] = {true, true, true, true};
  bool show_detail_ = false;
  int view_mode_ = kViewPluginOperations;
  bool display_cleared_ = false;
  static constexpr int LINE_LIMIT = 5000;
  static constexpr float DEFAULT_DOCK_HEIGHT = 200.0f;
  std::uint64_t last_seq_ = 0;
  std::uint64_t all_last_seq_ = 0;
  LogTailCursor cli_cursor_;
  LogTailCursor editor_cursor_;
  LogTailCursor debugger_cursor_;
  LogTailCursor all_cli_cursor_;
  LogTailCursor all_editor_cursor_;
  LogTailCursor all_debugger_cursor_;
  std::array<std::size_t, 4> last_filter_counts_{
      std::numeric_limits<std::size_t>::max(), std::numeric_limits<std::size_t>::max(),
      std::numeric_limits<std::size_t>::max(), std::numeric_limits<std::size_t>::max()};
  std::chrono::steady_clock::time_point last_poll_time_{};
  bool has_polled_ = false;

protected:
  static void _bind_methods();

public:
  GdaLogDock();
  void poll_new_entries();
  void _notification(int p_what);

private:
  void _update_theme();
  bool _level_enabled(int level_idx) const;
  bool _check_text(const std::string &haystack) const;
  void _trim_line_limit();
  void _append_styled(LogSeverity severity, const std::string &line);
  bool _add_operation_line(const OperationEvent &entry, int count = 1, const char *source_label = "");
  bool _add_json_line(const std::string &line, const char *source_label = "");
  void _append_raw_text(const std::string &text);
  void _update_filter_counts();
  void _consume_new_entries(const std::vector<OperationEvent> &entries);
  void _render_plugin_operations(bool incremental);
  void _render_file_view(const std::string &relative_dir, const char *label);
  void _render_editor_output();
  void _poll_jsonl_view(const std::string &relative_dir, LogTailCursor &cursor);
  void _poll_editor_view();
  void _sync_file_cursors();
  void _render_all_view(bool incremental);
  void _append_log_record(const LogRecord &record);
  void _on_source_toggled(bool active, int source_idx);
  void _rebuild_log();
  void _on_search_changed(const godot::String &text);
  void _on_filter_toggled(bool active, int level_idx);
  void _on_view_changed(int index);
  void _on_clear();
  void _on_collapse_toggled(bool enabled);
  void _on_detail_toggled(bool enabled);
  void _on_open_logs();
};

} // namespace game_develop_autopilot
