#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <limits>
#include <cstdint>
#include <string>
#include <vector>

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/editor_dock.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/rich_text_label.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "core/observability/log_record.hpp"
#include "core/observability/operation_log.hpp"
#include "core/path_util.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace log_dock_detail {

inline constexpr int kDefaultViewMode = 0;

inline bool view_counts_plugin_operations(int view_mode) {
  return view_mode == 0 || view_mode == 1;
}

inline std::string find_latest_events_file(const std::string &runs_dir) {
  const std::string parents[] = {parent_dir(runs_dir, 1), parent_dir(runs_dir, 2)};
  for (const std::string &parent : parents) {
    if (parent.empty()) continue;
    std::ifstream latest_in(to_fs_path(join_path(parent, "latest.json")), std::ios::binary);
    if (!latest_in) continue;
    try {
      const util::JsonValue latest(
          util::JsonValue::Parse(std::string((std::istreambuf_iterator<char>(latest_in)),
                                             std::istreambuf_iterator<char>())));
      const util::JsonValue *run_id = latest.Find("run_id");
      if (run_id && run_id->IsString() && !run_id->GetString().empty()) {
        const std::string candidate =
            join_path(join_path(runs_dir, run_id->GetString()), "events.jsonl");
        std::error_code ec;
        if (std::filesystem::is_regular_file(to_fs_path(candidate), ec) && !ec)
          return candidate;
      }
    } catch (...) {
    }
  }
  std::error_code ec;
  std::filesystem::directory_iterator it(to_fs_path(runs_dir), ec);
  if (ec) return std::string();
  std::vector<std::string> names;
  for (const auto &entry : it) {
    std::error_code entry_ec;
    if (!entry.is_directory(entry_ec) || entry_ec) continue;
    const std::string name = entry.path().filename().u8string();
    const std::string candidate = join_path(join_path(runs_dir, name), "events.jsonl");
    std::error_code file_ec;
    if (std::filesystem::is_regular_file(to_fs_path(candidate), file_ec) && !file_ec)
      names.push_back(name);
  }
  if (names.empty()) return std::string();
  std::sort(names.begin(), names.end(), std::greater<std::string>());
  return join_path(join_path(runs_dir, names.front()), "events.jsonl");
}

inline std::string read_jsonl_tail(const std::string &path,
                                   std::size_t max_bytes = 262144) {
  std::ifstream in(to_fs_path(path), std::ios::binary);
  if (!in) return std::string();
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  if (size <= 0) return std::string();
  std::streamoff offset = 0;
  if (static_cast<std::size_t>(size) > max_bytes) {
    offset = size - static_cast<std::streamoff>(max_bytes);
    if (offset > 0) {
      in.seekg(offset, std::ios::beg);
      std::string partial;
      std::getline(in, partial);
      offset = in.tellg();
      if (offset < 0) return std::string();
    }
  }
  in.seekg(offset, std::ios::beg);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

inline std::string operation_collapse_key(LogSeverity severity,
                                          const std::string &type,
                                          const std::string &message) {
  return std::to_string(static_cast<int>(severity)) + "\x1F" + type + "\x1F" + message;
}

struct OperationCollapseState {
  bool has_last = false;
  std::string last_key;
  int repeat_count = 0;

  int next(const std::string &key) {
    if (has_last && key == last_key) return ++repeat_count;
    has_last = true;
    last_key = key;
    repeat_count = 1;
    return 1;
  }

  void reset() {
    has_last = false;
    last_key.clear();
    repeat_count = 0;
  }
};

} // namespace log_dock_detail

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
  int view_mode_ = log_dock_detail::kDefaultViewMode;
  bool display_cleared_ = false;
  log_dock_detail::OperationCollapseState collapse_state_;
  bool last_collapse_line_added_ = false;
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
