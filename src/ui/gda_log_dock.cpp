#include "gda_log_dock.hpp"
#include "ui/log_dock_line_cap.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/h_flow_container.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "core/observability/debugger_run_log.hpp"
#include "core/observability/editor_output_log.hpp"
#include "core/observability/operation_log.hpp"
#include "core/path_util.hpp"
#include "util/input_guards.hpp"

namespace game_develop_autopilot {

using Json = util::JsonValue;

static const char *LEVEL_ICON_NAMES[4] = {"Debug", "Popup", "StatusWarning", "StatusError"};
static const char *LEVEL_TOOLTIPS[4] = {"Toggle debug messages.", "Toggle info messages.", "Toggle warnings.", "Toggle errors."};
static const char *SOURCE_LABELS[4] = {"Plugin", "CLI", "Editor", "Debugger"};
static const char *SOURCE_TOOLTIPS[4] = {
    "Toggle plugin records in the combined view.",
    "Toggle CLI records in the combined view.",
    "Toggle editor output records in the combined view.",
    "Toggle debugger run records in the combined view."};
static constexpr int POLL_INTERVAL_MS = 250;

namespace {

std::string lower_ascii(std::string text) {
  for (char &c : text) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return text;
}

int severity_index(const std::string &text) {
  const std::string s = lower_ascii(text);
  if (s == "debug") return 0;
  if (s == "warning" || s == "warn") return 2;
  if (s == "error") return 3;
  return 1;
}

LogSeverity severity_from_index(int idx) {
  switch (idx) {
  case 0: return LogSeverity::Debug;
  case 2: return LogSeverity::Warning;
  case 3: return LogSeverity::Error;
  default: return LogSeverity::Info;
  }
}

std::string read_whole_file(const std::string &path) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (!in) return std::string();
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string latest_events_file(const std::string &runs_dir) {
  return log_dock_detail::find_latest_events_file(runs_dir);
}

std::string logs_root_from_modules() {
  const std::string ops = OperationLog::instance().log_root();
  if (!ops.empty()) return parent_dir(ops, 1);
  const std::string editor = EditorOutputLog::instance().log_root();
  if (!editor.empty()) return parent_dir(editor, 1);
  return std::string();
}

} // namespace

GdaLogDock::GdaLogDock() {
  set_title("GDA Logs");
  set_icon_name("Node");
  set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
  set_closable(true);
  set_global(false);
  set_custom_minimum_size(godot::Vector2(0, DEFAULT_DOCK_HEIGHT));

  auto *main_vbox = memnew(godot::VBoxContainer);
  main_vbox->set_anchors_and_offsets_preset(godot::Control::PRESET_FULL_RECT);
  add_child(main_vbox);

  log_display = memnew(godot::RichTextLabel);
  log_display->set_threaded(true);
  log_display->set_use_bbcode(true);
  log_display->set_scroll_follow(true);
  log_display->set_selection_enabled(true);
  log_display->set_context_menu_enabled(true);
  log_display->set_focus_mode(godot::Control::FOCUS_CLICK);
  log_display->set_v_size_flags(godot::Control::SIZE_EXPAND_FILL);
  log_display->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
  log_display->set_deselect_on_focus_loss_enabled(false);
  main_vbox->add_child(log_display);

  auto *bottom_hf = memnew(godot::HFlowContainer);
  bottom_hf->set_alignment(godot::FlowContainer::ALIGNMENT_END);
  main_vbox->add_child(bottom_hf);

  clear_button = memnew(godot::Button);
  clear_button->set_theme_type_variation("BottomPanelButton");
  clear_button->set_focus_mode(godot::Control::FOCUS_ACCESSIBILITY);
  clear_button->set_tooltip_text("Clear the displayed view only; recorded log files are kept.");
  bottom_hf->add_child(clear_button);

  collapse_button = memnew(godot::Button);
  collapse_button->set_theme_type_variation("BottomPanelButton");
  collapse_button->set_focus_mode(godot::Control::FOCUS_ACCESSIBILITY);
  collapse_button->set_toggle_mode(true);
  collapse_button->set_tooltip_text("Collapse consecutive identical operation messages.");
  bottom_hf->add_child(collapse_button);

  detail_button = memnew(godot::Button);
  detail_button->set_theme_type_variation("BottomPanelButton");
  detail_button->set_focus_mode(godot::Control::FOCUS_ACCESSIBILITY);
  detail_button->set_toggle_mode(true);
  detail_button->set_pressed(false);
  detail_button->set_text("Detail");
  detail_button->set_tooltip_text("Show structured fields under each record.");
  bottom_hf->add_child(detail_button);

  open_logs_button = memnew(godot::Button);
  open_logs_button->set_theme_type_variation("BottomPanelButton");
  open_logs_button->set_focus_mode(godot::Control::FOCUS_ACCESSIBILITY);
  open_logs_button->set_text("Open Logs");
  const std::string root = logs_root_from_modules();
  open_logs_button->set_tooltip_text(root.empty() ? "Open the project GDA log directory." : godot::String::utf8((std::string("Open the GDA log directory: ") + root).c_str()));
  bottom_hf->add_child(open_logs_button);

  search_box = memnew(godot::LineEdit);
  search_box->set_custom_minimum_size(godot::Vector2(150, 0));
  search_box->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
  search_box->set_placeholder("Filter Messages");
  search_box->set_clear_button_enabled(true);
  bottom_hf->add_child(search_box);

  view_selector = memnew(godot::OptionButton);
  view_selector->add_item("All (Combined)");
  view_selector->add_item("Operations: Plugin");
  view_selector->add_item("Operations: CLI");
  view_selector->add_item("Editor Output");
  view_selector->add_item("Debugger Runs");
  view_selector->select(0);
  bottom_hf->add_child(view_selector);

  auto *source_box = memnew(godot::HBoxContainer);
  bottom_hf->add_child(source_box);
  for (int i = 0; i < 4; i++) {
    source_buttons[i] = memnew(godot::Button);
    source_buttons[i]->set_toggle_mode(true);
    source_buttons[i]->set_pressed(true);
    source_buttons[i]->set_text(SOURCE_LABELS[i]);
    source_buttons[i]->set_tooltip_text(SOURCE_TOOLTIPS[i]);
    source_buttons[i]->set_focus_mode(godot::Control::FOCUS_ACCESSIBILITY);
    source_buttons[i]->set_theme_type_variation("EditorLogFilterButton");
    source_box->add_child(source_buttons[i]);
  }

  auto *filter_box = memnew(godot::HBoxContainer);
  bottom_hf->add_child(filter_box);
  for (int i = 0; i < 4; i++) {
    filter_buttons[i] = memnew(godot::Button);
    filter_buttons[i]->set_toggle_mode(true);
    filter_buttons[i]->set_pressed(true);
    filter_buttons[i]->set_text("0");
    filter_buttons[i]->set_tooltip_text(LEVEL_TOOLTIPS[i]);
    filter_buttons[i]->set_focus_mode(godot::Control::FOCUS_ACCESSIBILITY);
    filter_buttons[i]->set_theme_type_variation("EditorLogFilterButton");
    filter_box->add_child(filter_buttons[i]);
  }

  search_box->connect("text_changed", callable_mp(this, &GdaLogDock::_on_search_changed));
  for (int i = 0; i < 4; i++) {
    filter_buttons[i]->connect("toggled", callable_mp(this, &GdaLogDock::_on_filter_toggled).bind(i));
  }
  for (int i = 0; i < 4; i++) {
    source_buttons[i]->connect("toggled", callable_mp(this, &GdaLogDock::_on_source_toggled).bind(i));
  }
  view_selector->connect("item_selected", callable_mp(this, &GdaLogDock::_on_view_changed));
  clear_button->connect("pressed", callable_mp(this, &GdaLogDock::_on_clear));
  collapse_button->connect("toggled", callable_mp(this, &GdaLogDock::_on_collapse_toggled));
  detail_button->connect("toggled", callable_mp(this, &GdaLogDock::_on_detail_toggled));
  open_logs_button->connect("pressed", callable_mp(this, &GdaLogDock::_on_open_logs));

  _update_theme();
  _rebuild_log();
}

void GdaLogDock::_bind_methods() {}

void GdaLogDock::_notification(int p_what) {
  switch (p_what) {
  case NOTIFICATION_ENTER_TREE:
  case NOTIFICATION_THEME_CHANGED:
    _update_theme();
    break;
  }
}

void GdaLogDock::_update_theme() {
  auto *editor = godot::EditorInterface::get_singleton();
  if (!editor) return;
  auto theme = editor->get_editor_theme();
  if (theme.is_null()) return;
  const godot::StringName editor_icons("EditorIcons");
  const godot::StringName editor_fonts("EditorFonts");
  const godot::StringName editor_type("Editor");
  theme_cache.error_color = theme->has_color("error_color", editor_type) ? theme->get_color("error_color", editor_type) : godot::Color(1, 0.3, 0.3);
  theme_cache.warning_color = theme->has_color("warning_color", editor_type) ? theme->get_color("warning_color", editor_type) : godot::Color(1, 0.85, 0.4);
  theme_cache.info_color = theme->has_color("font_color", editor_type) ? theme->get_color("font_color", editor_type) : godot::Color(0.9, 0.9, 0.9);
  theme_cache.debug_color = theme_cache.info_color * godot::Color(1, 1, 1, 0.6);
  if (theme->has_font("output_source", editor_fonts)) log_display->add_theme_font_override("normal_font", theme->get_font("output_source", editor_fonts));
  if (theme->has_font("output_source_bold", editor_fonts)) log_display->add_theme_font_override("bold_font", theme->get_font("output_source_bold", editor_fonts));
  if (theme->has_font("output_source_italic", editor_fonts)) log_display->add_theme_font_override("italics_font", theme->get_font("output_source_italic", editor_fonts));
  if (theme->has_font("output_source_mono", editor_fonts)) log_display->add_theme_font_override("mono_font", theme->get_font("output_source_mono", editor_fonts));
  if (theme->has_font_size("output_source_size", editor_fonts)) {
    const int fs = theme->get_font_size("output_source_size", editor_fonts);
    log_display->add_theme_font_size_override("normal_font_size", fs);
    log_display->add_theme_font_size_override("bold_font_size", fs);
    log_display->add_theme_font_size_override("italics_font_size", fs);
    log_display->add_theme_font_size_override("mono_font_size", fs);
  }
  log_display->add_theme_constant_override("text_highlight_h_padding", 0);
  log_display->add_theme_constant_override("text_highlight_v_padding", 0);
  if (theme->has_icon("Clear", editor_icons)) clear_button->set_button_icon(theme->get_icon("Clear", editor_icons));
  if (theme->has_icon("CombineLines", editor_icons)) collapse_button->set_button_icon(theme->get_icon("CombineLines", editor_icons));
  if (theme->has_icon("Search", editor_icons)) search_box->set_right_icon(theme->get_icon("Search", editor_icons));
  for (int i = 0; i < 4; i++) {
    if (theme->has_icon(LEVEL_ICON_NAMES[i], editor_icons)) filter_buttons[i]->set_button_icon(theme->get_icon(LEVEL_ICON_NAMES[i], editor_icons));
  }
}

bool GdaLogDock::_level_enabled(int level_idx) const {
  return level_idx >= 0 && level_idx < 4 && filter_buttons[level_idx]->is_pressed();
}

bool GdaLogDock::_check_text(const std::string &haystack) const {
  const godot::String filter = search_box->get_text();
  if (filter.is_empty()) return true;
  const std::string needle(filter.utf8().get_data());
  return lower_ascii(haystack).find(lower_ascii(needle)) != std::string::npos;
}

void GdaLogDock::_update_filter_counts() {
  std::array<std::size_t, 4> counts{0, 0, 0, 0};
  if (log_dock_detail::view_counts_plugin_operations(view_mode_))
    counts = OperationLog::instance().severity_counts();
  if (counts == last_filter_counts_) return;
  for (int i = 0; i < 4; i++) filter_buttons[i]->set_text(godot::String::num_int64(static_cast<int64_t>(counts[i])));
  last_filter_counts_ = counts;
}

void GdaLogDock::_trim_line_limit() {
  ui_detail::trim_log_paragraphs(
      [this]() { return log_display->get_paragraph_count(); },
      [this](int index) { log_display->remove_paragraph(index); }, LINE_LIMIT);
}

void GdaLogDock::_append_styled(LogSeverity severity, const std::string &line) {
  switch (severity) {
  case LogSeverity::Error: log_display->push_color(theme_cache.error_color); break;
  case LogSeverity::Warning: log_display->push_color(theme_cache.warning_color); break;
  case LogSeverity::Info: log_display->push_color(theme_cache.info_color); break;
  default: log_display->push_color(theme_cache.debug_color); break;
  }
  const std::string escaped = util::escape_bbcode(line);
  log_display->append_text(godot::String::utf8(escaped.c_str()));
  log_display->newline();
  log_display->pop();
  _trim_line_limit();
}

bool GdaLogDock::_add_operation_line(const OperationEvent &entry, int count, const char *source_label) {
  if (!_level_enabled(static_cast<int>(entry.severity))) return false;
  if (!_check_text(entry.message + " " + entry.type + " " + entry.source + " " + entry.request_id + " " + entry.task_id + " " + entry.cli_run_id + " " + entry.data.Dump())) return false;
  std::string prefix;
  if (source_label != nullptr && *source_label != '\0') prefix += std::string("[") + source_label + "] ";
  prefix += "[" + OperationLog::format_utc(entry.ts_ms).substr(11, 8) + "] #" + std::to_string(entry.seq) + " [" + operation_severity_name(entry.severity) + "/" + operation_category_name(entry.category) + "] ";
  if (count > 1) prefix += "(" + std::to_string(count) + ") ";
  _append_styled(entry.severity, prefix + entry.message);
  if (show_detail_) {
    std::string detail = "    type=" + entry.type + " source=" + entry.source;
    if (!entry.request_id.empty()) detail += " request_id=" + entry.request_id;
    if (!entry.task_id.empty()) detail += " task_id=" + entry.task_id;
    if (!entry.trace_id.empty()) detail += " trace_id=" + entry.trace_id;
    if (!entry.cli_run_id.empty()) detail += " cli_run_id=" + entry.cli_run_id;
    if (!entry.cli_project.empty()) detail += " cli_project=" + entry.cli_project;
    if (entry.duration_ms.has_value()) detail += " duration_ms=" + std::to_string(*entry.duration_ms);
    if (entry.data.IsObject() && !entry.data.Empty()) detail += " data=" + operation_truncate_utf8(entry.data.Dump(), 1024);
    log_display->push_color(theme_cache.debug_color);
    const std::string escaped = util::escape_bbcode(detail);
    log_display->append_text(godot::String::utf8(escaped.c_str()));
    log_display->newline();
    log_display->pop();
    _trim_line_limit();
  }
  return true;
}

bool GdaLogDock::_add_json_line(const std::string &line, const char *source_label) {
  if (line.empty()) return false;
  Json doc;
  try {
    doc = Json::Parse(line);
  } catch (...) {
    return false;
  }
  if (!doc.IsObject()) return false;
  if (!_check_text(line)) return false;
  const Json *sev = doc.Find("severity");
  const std::string sev_text = sev && sev->IsString() ? sev->GetString() : "info";
  const int idx = severity_index(sev_text);
  if (!_level_enabled(idx)) return false;
  const Json *ts = doc.Find("ts");
  const Json *seq = doc.Find("seq");
  const Json *type = doc.Find("type");
  const Json *msg = doc.Find("message");
  const Json *cat = doc.Find("category");
  const Json *data = doc.Find("data");
  std::string body = msg && msg->IsString() ? msg->GetString() : line;
  if (type && type->IsString() && type->GetString() == "debugger.error" && data && data->IsObject()) {
    const Json *file = data->Find("file");
    const Json *line_no = data->Find("line");
    if (file && file->IsString() && !file->GetString().empty()) {
      body += " (" + file->GetString();
      if (line_no && line_no->IsInt()) body += ":" + std::to_string(line_no->GetInt());
      body += ")";
    }
  }
  std::string prefix;
  if (source_label != nullptr && *source_label != '\0') prefix += std::string("[") + source_label + "] ";
  if (ts && ts->IsString() && ts->GetString().size() >= 19) prefix += "[" + ts->GetString().substr(11, 8) + "] ";
  if (seq && seq->IsInt()) prefix += "#" + std::to_string(seq->GetInt()) + " ";
  prefix += "[" + sev_text + "/";
  prefix += type && type->IsString() ? type->GetString() : (cat && cat->IsString() ? cat->GetString() : "event");
  prefix += "] ";
  _append_styled(severity_from_index(idx), prefix + body);
  if (show_detail_) {
    log_display->push_color(theme_cache.debug_color);
    const std::string escaped = util::escape_bbcode("    " + operation_truncate_utf8(line, 1536));
    log_display->append_text(godot::String::utf8(escaped.c_str()));
    log_display->newline();
    log_display->pop();
    _trim_line_limit();
  }
  return true;
}

void GdaLogDock::_append_raw_text(const std::string &text) {
  const std::string limited = text.size() > 262144 ? text.substr(text.size() - 262144) : text;
  log_display->push_color(theme_cache.info_color);
  std::size_t pos = 0;
  while (pos <= limited.size()) {
    std::size_t end = limited.find('\n', pos);
    const bool eof = end == std::string::npos;
    if (eof) end = limited.size();
    const std::string line = limited.substr(pos, end - pos);
    if (_check_text(line)) {
      const std::string escaped = util::escape_bbcode(line);
      log_display->append_text(godot::String::utf8(escaped.c_str()));
      log_display->newline();
      _trim_line_limit();
    }
    if (eof) break;
    pos = end + 1;
  }
  log_display->pop();
}

void GdaLogDock::_consume_new_entries(const std::vector<OperationEvent> &entries) {
  if (!collapse) {
    collapse_state_.reset();
    last_collapse_line_added_ = false;
    for (const OperationEvent &entry : entries) _add_operation_line(entry);
    return;
  }
  std::size_t index = 0;
  while (index < entries.size()) {
    std::size_t next = index + 1;
    while (next < entries.size() && entries[next].severity == entries[index].severity && entries[next].type == entries[index].type && entries[next].message == entries[index].message) ++next;
    const std::string key = log_dock_detail::operation_collapse_key(
        entries[index].severity, entries[index].type, entries[index].message);
    const int count = collapse_state_.next(key);
    if (count > static_cast<int>(next - index) && last_collapse_line_added_) {
      for (int i = 0; i < (show_detail_ ? 2 : 1); ++i) {
        const int paragraphs = log_display->get_paragraph_count();
        if (paragraphs > 0) log_display->remove_paragraph(paragraphs - 1);
      }
    }
    last_collapse_line_added_ = _add_operation_line(entries[index], count);
    if (!last_collapse_line_added_) collapse_state_.reset();
    index = next;
  }
}

void GdaLogDock::_render_plugin_operations(bool incremental) {
  OperationLog &log = OperationLog::instance();
  if (incremental) {
    std::uint64_t next_seq = 0;
    const auto entries = log.query_from(last_seq_, &next_seq);
    last_seq_ = next_seq;
    _consume_new_entries(entries);
  } else {
    std::uint64_t next_seq = 0;
    const auto entries = log.query_from(0, &next_seq);
    last_seq_ = next_seq;
    _consume_new_entries(entries);
  }
}

void GdaLogDock::_render_file_view(const std::string &relative_dir, const char *label) {
  const std::string root = logs_root_from_modules();
  std::string path;
  if (!root.empty()) path = latest_events_file(join_path(root, relative_dir));
  if (path.empty()) {
    _append_styled(LogSeverity::Info, std::string("No ") + label + " records yet.");
    return;
  }
  std::error_code file_ec;
  if (!std::filesystem::is_regular_file(std::filesystem::u8path(path), file_ec) || file_ec) {
    _append_styled(LogSeverity::Info, std::string("No readable ") + label + " records yet.");
    return;
  }
  std::istringstream in(log_dock_detail::read_jsonl_tail(path));
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    _add_json_line(line);
  }
}

void GdaLogDock::_render_editor_output() {
  if (!EditorOutputLog::instance().active()) {
    _append_styled(LogSeverity::Info, "Editor output archive is not active.");
    return;
  }
  _append_raw_text(EditorOutputLog::instance().read_current(262144));
}

void GdaLogDock::_rebuild_log() {
  log_display->clear();
  display_cleared_ = false;
  collapse_state_.reset();
  last_collapse_line_added_ = false;
  last_poll_time_ = std::chrono::steady_clock::now();
  has_polled_ = true;
  _update_filter_counts();
  switch (view_mode_) {
  case kViewAll: _render_all_view(false); break;
  case kViewPluginOperations: _render_plugin_operations(false); break;
  case kViewCliOperations: _render_file_view("cli/operations/runs", "CLI operation"); break;
  case kViewEditorOutput: _render_editor_output(); break;
  case kViewDebugger: _render_file_view("debugger/runs", "debugger run"); break;
  }
  _sync_file_cursors();
}

void GdaLogDock::_poll_jsonl_view(const std::string &relative_dir, LogTailCursor &cursor) {
  const std::string root = logs_root_from_modules();
  std::string path;
  if (!root.empty()) path = latest_events_file(join_path(root, relative_dir));
  const auto records = read_jsonl_new(cursor, path, path, LogSourceKind::Cli);
  for (const auto &record : records) _add_json_line(record.raw);
}

void GdaLogDock::_poll_editor_view() {
  auto &editor = EditorOutputLog::instance();
  if (!editor.active()) return;
  const std::string text = editor.read_current(262144);
  const auto records =
      read_text_new(editor_cursor_, editor.output_path(), editor.segment_id(), text);
  for (const auto &record : records) {
    if (!_level_enabled(static_cast<int>(record.severity))) continue;
    _append_raw_text(record.raw);
  }
}

void GdaLogDock::_sync_file_cursors() {
  const std::string root = logs_root_from_modules();
  if (!root.empty()) {
    const std::string cli = latest_events_file(join_path(root, "cli/operations/runs"));
    read_jsonl_new(cli_cursor_, cli, cli, LogSourceKind::Cli);
    const std::string debugger = latest_events_file(join_path(root, "debugger/runs"));
    read_jsonl_new(debugger_cursor_, debugger, debugger, LogSourceKind::Debugger);
  }
  auto &editor = EditorOutputLog::instance();
  if (editor.active()) {
    read_text_new(editor_cursor_, editor.output_path(), editor.segment_id(),
                  editor.read_current(262144));
  }
}

void GdaLogDock::_render_all_view(bool incremental) {
  OperationLog &log = OperationLog::instance();
  std::uint64_t next_seq = 0;
  const auto ops = log.query_from(incremental ? all_last_seq_ : 0, &next_seq);
  all_last_seq_ = next_seq;
  if (source_enabled[0]) {
    for (const auto &op : ops) _add_operation_line(op, 1, SOURCE_LABELS[0]);
  }
  if (!incremental) {
    all_cli_cursor_ = LogTailCursor{};
    all_editor_cursor_ = LogTailCursor{};
    all_debugger_cursor_ = LogTailCursor{};
  }
  const std::string root = logs_root_from_modules();
  std::string cli;
  std::string debugger;
  if (!root.empty()) {
    cli = latest_events_file(join_path(root, "cli/operations/runs"));
    debugger = latest_events_file(join_path(root, "debugger/runs"));
  }
  const auto cli_records = read_jsonl_new(all_cli_cursor_, cli, cli, LogSourceKind::Cli);
  auto &editor = EditorOutputLog::instance();
  std::vector<LogRecord> editor_records;
  if (editor.active()) {
    editor_records = read_text_new(all_editor_cursor_, editor.output_path(),
                                   editor.segment_id(), editor.read_current(262144));
  }
  const auto debugger_records =
      read_jsonl_new(all_debugger_cursor_, debugger, debugger, LogSourceKind::Debugger);
  for (const auto &record : cli_records) _append_log_record(record);
  for (const auto &record : editor_records) _append_log_record(record);
  for (const auto &record : debugger_records) _append_log_record(record);
}

void GdaLogDock::_append_log_record(const LogRecord &record) {
  const int idx = static_cast<int>(record.source);
  if (idx < 0 || idx >= 4 || !source_enabled[idx]) return;
  if (!_level_enabled(static_cast<int>(record.severity))) return;
  if (!_check_text(record.message + " " + record.type + " " + record.category + " " + record.raw)) return;
  const char *label = SOURCE_LABELS[idx];
  if (record.source == LogSourceKind::Editor) {
    _append_styled(record.severity, std::string("[") + label + "] " + record.raw);
    return;
  }
  _add_json_line(record.raw, label);
}

void GdaLogDock::_on_source_toggled(bool active, int source_idx) {
  if (source_idx < 0 || source_idx >= 4) return;
  source_enabled[source_idx] = active;
  _rebuild_log();
}

void GdaLogDock::poll_new_entries() {
  const auto now = std::chrono::steady_clock::now();
  const bool fast_poll = view_mode_ == kViewPluginOperations || view_mode_ == kViewAll;
  const auto interval = fast_poll ? POLL_INTERVAL_MS : 500;
  if (has_polled_ && now - last_poll_time_ < std::chrono::milliseconds(interval)) return;
  last_poll_time_ = now;
  has_polled_ = true;
  if (view_mode_ == kViewAll) {
    _render_all_view(true);
    _update_filter_counts();
    return;
  }
  if (view_mode_ == kViewPluginOperations) {
    _render_plugin_operations(true);
    _update_filter_counts();
    return;
  }
  if (display_cleared_) return;
  switch (view_mode_) {
  case kViewCliOperations: _poll_jsonl_view("cli/operations/runs", cli_cursor_); break;
  case kViewEditorOutput: _poll_editor_view(); break;
  case kViewDebugger: _poll_jsonl_view("debugger/runs", debugger_cursor_); break;
  default: break;
  }
}

void GdaLogDock::_on_search_changed(const godot::String &) { _rebuild_log(); }
void GdaLogDock::_on_filter_toggled(bool, int) { _rebuild_log(); }
void GdaLogDock::_on_view_changed(int index) {
  view_mode_ = index;
  _rebuild_log();
}

void GdaLogDock::_on_clear() {
  if (view_mode_ == kViewPluginOperations) {
    OperationLog::instance().clear_memory();
    last_seq_ = OperationLog::instance().next_sequence();
  }
  if (view_mode_ == kViewAll) {
    OperationLog::instance().clear_memory();
    all_last_seq_ = OperationLog::instance().next_sequence();
    all_cli_cursor_ = LogTailCursor{};
    all_editor_cursor_ = LogTailCursor{};
    all_debugger_cursor_ = LogTailCursor{};
    const std::string all_root = logs_root_from_modules();
    if (!all_root.empty()) {
      const std::string cli = latest_events_file(join_path(all_root, "cli/operations/runs"));
      read_jsonl_new(all_cli_cursor_, cli, cli, LogSourceKind::Cli);
      const std::string debugger = latest_events_file(join_path(all_root, "debugger/runs"));
      read_jsonl_new(all_debugger_cursor_, debugger, debugger, LogSourceKind::Debugger);
    }
    auto &all_editor = EditorOutputLog::instance();
    if (all_editor.active()) {
      read_text_new(all_editor_cursor_, all_editor.output_path(), all_editor.segment_id(),
                    all_editor.read_current(262144));
    }
  }
  log_display->clear();
  display_cleared_ = true;
  collapse_state_.reset();
  last_collapse_line_added_ = false;
  _update_filter_counts();
}

void GdaLogDock::_on_collapse_toggled(bool enabled) {
  collapse = enabled;
  _rebuild_log();
}

void GdaLogDock::_on_detail_toggled(bool enabled) {
  show_detail_ = enabled;
  _rebuild_log();
}

void GdaLogDock::_on_open_logs() {
  const std::string dir = logs_root_from_modules();
  godot::OS *os = godot::OS::get_singleton();
  godot::Error err = godot::Error::ERR_UNAVAILABLE;
  if (os && !dir.empty()) err = os->shell_open(godot::String::utf8(dir.c_str()));
  if (err != godot::Error::OK) {
    OperationLog::instance().log_typed(LogSeverity::Error, OperationCategory::System, "log_dock.open_failed", "ui", "Open logs directory failed: " + dir, Json(Json::object_tag));
  }
}

} // namespace game_develop_autopilot
