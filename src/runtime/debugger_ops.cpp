#include "runtime/debugger_ops.hpp"
#include "runtime/debugger_session_ids.hpp"
#include "runtime/debugger_time.hpp"
#include "core/observability/debugger_run_log.hpp"
#include "core/observability/editor_output_log.hpp"
#include "core/observability/operation_log.hpp"
#include "util/project_path.hpp"
#include "runtime/gda_protocol.hpp"
#include "runtime/runtime_ops.hpp"
#include "util/error_util.hpp"
#include "util/project_path.hpp"
#include "util/api_host_context.hpp"
#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <godot_cpp/classes/editor_debugger_plugin.hpp>
#include <godot_cpp/classes/editor_debugger_session.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/script_editor.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/logger.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/script_backtrace.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <deque>
#include <vector>

namespace game_develop_autopilot {
namespace debugger_ops {

namespace {

struct LogEntry {
  std::string text;
  bool is_error;
  uint64_t timestamp_ms;
  size_t seq = 0;
};

struct ErrorEntry {
  int hr, min, sec, msec;
  std::string source_file, source_func;
  int source_line;
  std::string error, error_descr;
  bool is_warning;
  std::vector<std::string> stack_files;
  std::vector<std::string> stack_funcs;
  std::vector<int> stack_lines;
};

struct GameOutputEntry {
  std::string text;
  int type;
  uint64_t timestamp_ms;
};

struct StackFrame {
  std::string file;
  int line;
  std::string func;
};

struct MonitorFrame {
  std::vector<double> values;
  uint64_t timestamp_ms;
};

class DebuggerCapture {
public:
  static DebuggerCapture &instance() {
    static DebuggerCapture inst;
    return inst;
  }

  void add_log_entry(const std::string &text, bool is_error) {
    std::lock_guard<std::mutex> lock(mtx_);
    log_buffer_.push_back({text, is_error, now_ms(), ++total_log_count_});
    if (log_buffer_.size() > MAX_LOG)
      log_buffer_.pop_front();
  }

  size_t stack_size() {
    std::lock_guard<std::mutex> lock(mtx_);
    return stack_.size();
  }

  std::string get_log_text(size_t limit) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    size_t start =
        (limit >= log_buffer_.size()) ? 0 : log_buffer_.size() - limit;
    for (size_t i = start; i < log_buffer_.size(); i++) {
      auto &e = log_buffer_[i];
      oss << "[" << ms_to_time(e.timestamp_ms) << "] "
          << (e.is_error ? "[ERROR] " : "[INFO] ") << e.text << "\n";
    }
    return oss.str();
  }

  size_t log_count() {
    std::lock_guard<std::mutex> lock(mtx_);
    return total_log_count_;
  }

  size_t error_count(size_t limit) {
    std::lock_guard<std::mutex> lock(mtx_);
    size_t start = (limit >= log_buffer_.size()) ? 0 : log_buffer_.size() - limit;
    size_t count = 0;
    for (size_t i = start; i < log_buffer_.size(); i++) {
      if (log_buffer_[i].is_error)
        ++count;
    }
    return count;
  }

  std::string get_log_text_since(size_t since_count, bool errors_only) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    for (const auto &e : log_buffer_) {
      if (e.seq <= since_count || (errors_only && !e.is_error))
        continue;
      oss << "[" << ms_to_time(e.timestamp_ms) << "] "
          << (e.is_error ? "[ERROR] " : "[INFO] ") << e.text << "\n";
    }
    return oss.str();
  }

  std::string get_log_text_since_success(size_t since_count) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    for (const auto &e : log_buffer_) {
      if (e.seq <= since_count || e.is_error)
        continue;
      oss << "[" << ms_to_time(e.timestamp_ms) << "] "
          << "[INFO] " << e.text << "\n";
    }
    return oss.str();
  }

  std::string get_errors_text(size_t limit) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    size_t start = (limit >= errors_.size()) ? 0 : errors_.size() - limit;
    for (size_t i = start; i < errors_.size(); i++) {
      auto &e = errors_[i];
      oss << "[" << (e.is_warning ? "WARNING" : "ERROR") << "] "
          << std::setfill('0') << std::setw(2) << e.hr << ":"
          << std::setfill('0') << std::setw(2) << e.min << ":"
          << std::setfill('0') << std::setw(2) << e.sec << " - "
          << e.source_file << ":" << e.source_line << " @ " << e.source_func
          << "(): " << e.error << "\n";
      if (!e.error_descr.empty())
        oss << "  " << e.error_descr << "\n";
      if (!e.stack_files.empty()) {
        oss << "  Stack:\n";
        for (size_t j = 0; j < e.stack_files.size(); j++)
          oss << "    " << e.stack_files[j] << ":" << e.stack_lines[j] << " @ "
              << e.stack_funcs[j] << "()\n";
      }
      oss << "  ───\n\n";
    }
    return oss.str();
  }

  game_develop_autopilot::util::JsonValue get_grouped_errors(size_t group_limit) {
    std::lock_guard<std::mutex> lock(mtx_);
    struct Group {
      size_t count = 0;
      size_t first_index = 0;
      size_t last_index = 0;
      size_t sample = 0;
    };
    std::unordered_map<std::string, size_t> index_by_key;
    std::vector<Group> groups;
    auto time_text = [](const ErrorEntry &e) {
      char buf[16];
      snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d", e.hr, e.min, e.sec,
               e.msec);
      return std::string(buf);
    };
    for (size_t i = 0; i < errors_.size(); i++) {
      const ErrorEntry &e = errors_[i];
      const std::string key = e.source_file + "\n" + e.source_func + "\n" +
                              std::to_string(e.source_line) + "\n" + e.error;
      auto it = index_by_key.find(key);
      if (it == index_by_key.end()) {
        Group group;
        group.count = 1;
        group.first_index = i;
        group.last_index = i;
        group.sample = i;
        index_by_key.emplace(key, groups.size());
        groups.push_back(group);
      } else {
        Group &group = groups[it->second];
        group.count++;
        group.last_index = i;
      }
    }
    std::vector<size_t> order(groups.size());
    for (size_t i = 0; i < order.size(); i++)
      order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
      return groups[a].count > groups[b].count;
    });
    if (group_limit < order.size())
      order.resize(group_limit);
    game_develop_autopilot::util::JsonValue arr(game_develop_autopilot::util::JsonValue::array_tag);
    for (size_t gi : order) {
      const ErrorEntry &sample = errors_[groups[gi].sample];
      game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
      item["count"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(groups[gi].count));
      item["first_time"] =
          game_develop_autopilot::util::JsonValue(time_text(errors_[groups[gi].first_index]));
      item["last_time"] =
          game_develop_autopilot::util::JsonValue(time_text(errors_[groups[gi].last_index]));
      item["file"] = game_develop_autopilot::util::JsonValue(sample.source_file);
      item["func"] = game_develop_autopilot::util::JsonValue(sample.source_func);
      item["line"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(sample.source_line));
      item["error"] = game_develop_autopilot::util::JsonValue(sample.error);
      item["descr"] = game_develop_autopilot::util::JsonValue(sample.error_descr);
      item["is_warning"] = game_develop_autopilot::util::JsonValue(sample.is_warning);
      game_develop_autopilot::util::JsonValue stack(game_develop_autopilot::util::JsonValue::array_tag);
      const size_t frames =
          std::min<size_t>(sample.stack_files.size(), 8);
      for (size_t j = 0; j < frames; j++) {
        stack.PushBack(game_develop_autopilot::util::JsonValue(sample.stack_files[j] + ":" +
                                      std::to_string(sample.stack_lines[j]) +
                                      " @ " + sample.stack_funcs[j] + "()"));
      }
      item["stack"] = std::move(stack);
      arr.PushBack(std::move(item));
    }
    game_develop_autopilot::util::JsonValue result(game_develop_autopilot::util::JsonValue::object_tag);
    result["grouped"] = game_develop_autopilot::util::JsonValue(true);
    result["groups"] = std::move(arr);
    result["total_errors"] =
        game_develop_autopilot::util::JsonValue(static_cast<int64_t>(errors_.size()));
    result["total_groups"] =
        game_develop_autopilot::util::JsonValue(static_cast<int64_t>(groups.size()));
    return result;
  }

  std::string get_game_output_text(size_t limit) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    size_t start =
        (limit >= game_output_.size()) ? 0 : game_output_.size() - limit;
    for (size_t i = start; i < game_output_.size(); i++) {
      auto &e = game_output_[i];
      std::string pfx =
          e.type == 0 ? "[STD] " : (e.type == 1 ? "[ERR] " : "[RICH] ");
      oss << pfx << e.text << "\n";
    }
    return oss.str();
  }

  std::string get_stack_dump_text() {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    oss << "Stack Trace (" << stack_.size() << " frames):\n";
    for (size_t i = 0; i < stack_.size(); i++)
      oss << "  #" << i << " " << stack_[i].file << ":" << stack_[i].line
          << " @ " << stack_[i].func << "()\n";
    return oss.str();
  }

  std::string get_scene_tree_text() {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ostringstream oss;
    for (auto &line : scene_tree_lines_)
      oss << line << "\n";
    return oss.str();
  }

  std::string get_monitors_text(size_t count) {
    std::lock_guard<std::mutex> lock(mtx_);
    static const char *names[] = {"FPS",
                                  "Time Process (ms)",
                                  "Time Physics (ms)",
                                  "Time Navigation (ms)",
                                  "Static Memory (MB)",
                                  "Static Memory Max (MB)",
                                  "Message Buffer Max (MB)",
                                  "Objects",
                                  "Resources",
                                  "Nodes",
                                  "Orphan Nodes",
                                  "Render Objects/Frame",
                                  "Render Primitives/Frame",
                                  "Render Draw Calls/Frame",
                                  "Video Mem Used (MB)",
                                  "Texture Mem Used (MB)",
                                  "Buffer Mem Used (MB)",
                                  "Physics 2D Active Objects",
                                  "Physics 2D Collision Pairs",
                                  "Physics 2D Islands",
                                  "Physics 3D Active Objects",
                                  "Physics 3D Collision Pairs",
                                  "Physics 3D Islands",
                                  "Audio Output Latency (ms)",
                                  "Nav Active Maps",
                                  "Nav Regions",
                                  "Nav Agents",
                                  "Nav Links",
                                  "Nav Polygons",
                                  "Nav Edges",
                                  "Nav Edge Merges",
                                  "Nav Edge Connections",
                                  "Nav Edge Frees",
                                  "Nav Obstacles"};
    std::ostringstream oss;
    size_t start = (count >= monitors_.size()) ? 0 : monitors_.size() - count;
    for (size_t i = start; i < monitors_.size(); i++) {
      oss << "Monitor Frame #" << (i + 1) << ":\n";
      size_t n = std::min(monitors_[i].values.size(),
                          sizeof(names) / sizeof(names[0]));
      for (size_t j = 0; j < n; j++)
        oss << "  " << names[j] << ": " << monitors_[i].values[j] << "\n";
    }
    return oss.str();
  }

  std::string get_session_info_text() {
    std::lock_guard<std::mutex> lock(mtx_);
    bool active = capture_session_active();
    bool breaked = capture_session_breaked();
    size_t session_count = 0;
    auto *plugin = DebugCapturePlugin::get_instance();
    if (plugin)
      session_count = plugin->get_session_ids().size();
    std::ostringstream oss;
    oss << "Debug Session:\n";
    oss << "  Active: " << (active ? "true" : "false") << "\n";
    oss << "  Breaked: " << (breaked ? "true" : "false") << "\n";
    oss << "  Running: " << (active && !breaked ? "true" : "false") << "\n";
    oss << "  Sessions: " << session_count << "\n";
    return oss.str();
  }

private:
  DebuggerCapture() = default;
  static uint64_t now_ms() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());
  }
  static std::string ms_to_time(uint64_t ms) { return format_ms_time(ms); }

  std::deque<LogEntry> log_buffer_;
  size_t total_log_count_ = 0;
  std::vector<ErrorEntry> errors_;
  std::vector<GameOutputEntry> game_output_;
  std::vector<StackFrame> stack_;
  std::vector<std::string> scene_tree_lines_;
  std::vector<MonitorFrame> monitors_;
  std::mutex mtx_;
  static constexpr size_t MAX_LOG = 2000;
  static constexpr size_t MAX_ERRORS = 500;
  static constexpr size_t MAX_GAME_OUTPUT = 2000;
};

struct RenameHint {
  const char *old_name;
  const char *new_name;
};

const RenameHint RENAME_HINTS[] = {
    {"frames", "sprite_frames"},
    {"cast_to", "target_position"},
    {"rect_position", "position"},
    {"rect_global_position", "global_position"},
    {"rect_size", "size"},
    {"rect_min_size", "custom_minimum_size"},
    {"rect_rotation", "rotation"},
    {"rect_scale", "scale"},
    {"rect_pivot_offset", "pivot_offset"},
    {"translation", "position"},
};

constexpr const char INVALID_ACCESS_MARKER[] =
    "Invalid access to property or key '";

std::string append_rename_hint(const std::string &error_text) {
  size_t marker_pos = error_text.find(INVALID_ACCESS_MARKER);
  if (marker_pos == std::string::npos) {
    return error_text;
  }
  size_t key_start = marker_pos + sizeof(INVALID_ACCESS_MARKER) - 1;
  size_t key_end = error_text.find('\'', key_start);
  if (key_end == std::string::npos) {
    return error_text;
  }
  std::string key = error_text.substr(key_start, key_end - key_start);
  constexpr const char *BASE_TYPE_SUFFIX = " on a base object of type '";
  size_t suffix_pos = error_text.find(BASE_TYPE_SUFFIX, key_end);
  if (suffix_pos != std::string::npos) {
    size_t type_start = suffix_pos + sizeof(BASE_TYPE_SUFFIX) - 1;
    size_t type_end = error_text.find('\'', type_start);
    if (type_end != std::string::npos) {
      std::string base_type =
          error_text.substr(type_start, type_end - type_start);
      bool is_packed_array =
          base_type.compare(0, 6, "Packed") == 0 && base_type.size() >= 11 &&
          base_type.compare(base_type.size() - 5, 5, "Array") == 0;
      if (base_type == "Dictionary" || base_type == "Array" ||
          is_packed_array) {
        return error_text;
      }
    }
  }
  for (const RenameHint &hint : RENAME_HINTS) {
    if (key != hint.old_name) {
      continue;
    }
    std::string hinted = error_text;
    if (!hinted.empty() && hinted.back() != '\n') {
      hinted += '\n';
    }
    hinted += "Hint: did you mean '";
    hinted += hint.new_name;
    hinted += "'? The old Godot 3 name '";
    hinted += hint.old_name;
    hinted += "' was renamed in Godot 4.";
    return hinted;
  }
  return error_text;
}

} // namespace

void capture_add_log_entry(const std::string &text, bool is_error) {
  DebuggerCapture::instance().add_log_entry(text, is_error);
}
std::string capture_get_log_text(size_t limit) {
  return DebuggerCapture::instance().get_log_text(limit);
}
std::string capture_get_errors_text(size_t limit) {
  return DebuggerCapture::instance().get_errors_text(limit);
}
std::string capture_get_game_output_text(size_t limit) {
  return DebuggerCapture::instance().get_game_output_text(limit);
}
std::string capture_get_stack_dump_text() {
  return DebuggerCapture::instance().get_stack_dump_text();
}
size_t capture_stack_size() { return DebuggerCapture::instance().stack_size(); }
std::string capture_get_scene_tree_text() {
  return DebuggerCapture::instance().get_scene_tree_text();
}
std::string capture_get_monitors_text(size_t count) {
  return DebuggerCapture::instance().get_monitors_text(count);
}
std::string capture_get_session_info_text() {
  return DebuggerCapture::instance().get_session_info_text();
}
bool capture_session_active() {
  auto *plugin = DebugCapturePlugin::get_instance();
  if (!plugin)
    return false;
  for (int32_t id : plugin->get_session_ids()) {
    auto s = plugin->get_session(id);
    if (s.is_valid() && s->is_active())
      return true;
  }
  return false;
}
bool capture_session_breaked() {
  auto *plugin = DebugCapturePlugin::get_instance();
  if (!plugin)
    return false;
  for (int32_t id : plugin->get_session_ids()) {
    auto s = plugin->get_session(id);
    if (s.is_valid() && s->is_breaked())
      return true;
  }
  return false;
}
size_t capture_log_count() { return DebuggerCapture::instance().log_count(); }
std::string capture_new_error_text(size_t since_count) {
  return append_rename_hint(
      DebuggerCapture::instance().get_log_text_since(since_count, true));
}
std::string capture_new_output_text(size_t since_count) {
  return DebuggerCapture::instance().get_log_text_since_success(since_count);
}

std::atomic<DebugCapturePlugin *> DebugCapturePlugin::s_instance{nullptr};

void DebugCapturePlugin::_notification(int p_what) {
  if (p_what == godot::Object::NOTIFICATION_PREDELETE) {
    s_instance.store(nullptr, std::memory_order_release);
    std::vector<int32_t> ids;
    {
      std::lock_guard<std::mutex> lock(session_mtx_);
      ids = session_ids_;
    }
    for (int32_t id : ids) {
      stop_hello_retry(id);
      forget_ready_session(id);
    }
    std::lock_guard<std::mutex> lock(session_mtx_);
    session_ids_.clear();
  }
}

void OutputCaptureLogger::_log_error(const godot::String &p_function,
                                     const godot::String &p_file,
                                     int32_t p_line,
                                     const godot::String &p_code,
                                     const godot::String &p_rationale, bool,
                                     int32_t,
                                     const godot::TypedArray<
                                         godot::Ref<godot::ScriptBacktrace>> &) {
  std::string text(p_file.utf8().ptr());
  text += ":";
  text += std::to_string(p_line);
  text += " - ";
  text += p_rationale.utf8().ptr();
  if (p_code.length() > 0) {
    text += " (";
    text += p_code.utf8().ptr();
    text += ")";
  }
  game_develop_autopilot::debugger_ops::capture_add_log_entry(text, true);
  game_develop_autopilot::EditorOutputLog::instance().append(text, true);
}

void OutputCaptureLogger::_log_message(const godot::String &p_message,
                                       bool p_error) {
  const std::string text(p_message.utf8().ptr());
  game_develop_autopilot::debugger_ops::capture_add_log_entry(text, p_error);
  game_develop_autopilot::EditorOutputLog::instance().append(text, p_error);
}

bool DebugCapturePlugin::_has_capture(const godot::String &p_name) const {
  std::string n = p_name.utf8().ptr();
  return n == "gda";
}

void DebugCapturePlugin::_setup_session(int32_t p_session_id) {
  {
    std::lock_guard<std::mutex> lock(session_mtx_);
    append_unique_session_id(session_ids_, p_session_id);
    ready_session_ids_.erase(std::remove(ready_session_ids_.begin(),
                                         ready_session_ids_.end(),
                                         p_session_id),
                             ready_session_ids_.end());
  }
  session_ = get_session(p_session_id);
  if (session_.is_valid()) {
    game_develop_autopilot::debugger_ops::capture_add_log_entry(
        "Debug session started", false);
    if (p_session_id > 0) {
      game_develop_autopilot::EditorOutputLog::instance().begin_segment("game.launch");
      game_develop_autopilot::DebuggerSessionIndex::instance().session_started(p_session_id);
    }
  }
  start_hello_retry(p_session_id);
}

void DebugCapturePlugin::_bind_methods() {
  godot::ClassDB::bind_method(
      godot::D_METHOD("_on_hello_timer", "session_id"),
      &DebugCapturePlugin::_on_hello_timer);
}

SessionReadiness DebugCapturePlugin::readiness(int32_t id) const {
  std::lock_guard<std::mutex> lock(session_mtx_);
  auto it = readiness_.find(id);
  return it == readiness_.end() ? SessionReadiness{} : it->second;
}

void DebugCapturePlugin::send_hello(int32_t id) {
  godot::Ref<godot::EditorDebuggerSession> session;
  {
    std::lock_guard<std::mutex> lock(session_mtx_);
    if (std::find(session_ids_.begin(), session_ids_.end(), id) ==
        session_ids_.end())
      return;
  }
  session = get_session(id);
  if (session.is_null())
    return;
  godot::Array payload;
  session->send_message(
      godot::StringName(game_develop_autopilot::GDA_MSG_HELLO.data()), payload);
}

void DebugCapturePlugin::_on_hello_timer(int32_t session_id) {
  const SessionReadiness state = readiness(session_id);
  if (state.ready || !has_session(session_id)) {
    stop_hello_retry(session_id);
    return;
  }
  if (state.hello_attempts >= kMaxHelloAttempts) {
    stop_hello_retry(session_id);
    return;
  }
  send_hello(session_id);
  {
    std::lock_guard<std::mutex> lock(session_mtx_);
    SessionReadiness &entry = readiness_[session_id];
    entry.hello_attempts += 1;
    entry.last_hello_ms = godot::Time::get_singleton()
                              ? godot::Time::get_singleton()->get_ticks_msec()
                              : 0;
  }
  auto *tree = godot::Engine::get_singleton()
                   ? godot::Engine::get_singleton()->get_main_loop()
                   : nullptr;
  auto *scene_tree = godot::Object::cast_to<godot::SceneTree>(tree);
  if (scene_tree == nullptr)
    return;
  godot::Ref<godot::SceneTreeTimer> timer =
      scene_tree->create_timer(0.25, true, false, true);
  if (timer.is_null())
    return;
  timer->connect("timeout",
                 godot::Callable(this, godot::StringName("_on_hello_timer"))
                     .bind(session_id));
  std::lock_guard<std::mutex> lock(session_mtx_);
  hello_timers_[session_id] = timer;
}

void DebugCapturePlugin::start_hello_retry(int32_t id) {
  {
    std::lock_guard<std::mutex> lock(session_mtx_);
    SessionReadiness &entry = readiness_[id];
    entry = SessionReadiness{};
  }
  _on_hello_timer(id);
}

void DebugCapturePlugin::stop_hello_retry(int32_t id) const {
  godot::Ref<godot::SceneTreeTimer> timer;
  {
    std::lock_guard<std::mutex> lock(session_mtx_);
    auto it = hello_timers_.find(id);
    if (it != hello_timers_.end()) {
      timer = it->second;
      hello_timers_.erase(it);
    }
  }
  timer.unref();
}

std::vector<int32_t> DebugCapturePlugin::get_session_ids() {
  std::vector<int32_t> ids;
  {
    std::lock_guard<std::mutex> lock(session_mtx_);
    ids = session_ids_;
  }
  std::vector<int32_t> dead;
  const std::vector<int32_t> live = prune_session_ids(
      ids,
      [this](int32_t id) {
        const auto session = get_session(id);
        return session.is_valid() && session->is_active();
      },
      [&](int32_t id) { dead.push_back(id); });
  for (int32_t id : dead) {
    stop_hello_retry(id);
    forget_ready_session(id);
  }
  if (!dead.empty()) {
    std::lock_guard<std::mutex> lock(session_mtx_);
    session_ids_.erase(
        std::remove_if(session_ids_.begin(), session_ids_.end(),
                       [&](int32_t id) {
                         return std::find(dead.begin(), dead.end(), id) !=
                                dead.end();
                       }),
        session_ids_.end());
  }
  return live;
}

void DebugCapturePlugin::forget_ready_session(int32_t session_id) const {
  std::lock_guard<std::mutex> lock(session_mtx_);
  ready_session_ids_.erase(std::remove(ready_session_ids_.begin(),
                                       ready_session_ids_.end(), session_id),
                           ready_session_ids_.end());
  scene_ready_session_ids_.erase(
      std::remove(scene_ready_session_ids_.begin(),
                  scene_ready_session_ids_.end(), session_id),
      scene_ready_session_ids_.end());
  readiness_.erase(session_id);
  hello_timers_.erase(session_id);
}

bool DebugCapturePlugin::_capture(const godot::String &p_message,
                                  const godot::Array &p_data,
                                  int32_t p_session_id) {
  std::string msg = p_message.utf8().ptr();

  if (msg == std::string(game_develop_autopilot::GDA_MSG_READY)) {
    bool scene_ready = false;
    game_develop_autopilot::util::JsonValue ready_body;
    bool have_ready_body = false;
    if (p_data.size() >= 1) {
      const std::string ready_text =
          std::string(godot::String(p_data[0]).utf8().ptr());
      try {
        ready_body = game_develop_autopilot::util::JsonValue::Parse(ready_text);
        have_ready_body = ready_body.IsObject();
      } catch (...) {
        have_ready_body = false;
      }
      if (have_ready_body) {
        if (const game_develop_autopilot::util::JsonValue *flag =
                ready_body.Find(game_develop_autopilot::GDA_FIELD_SCENE_READY)) {
          if (flag->IsBool()) {
            scene_ready = flag->GetBool();
          }
        }
      }
    }
    bool newly_ready = false;
    {
      std::lock_guard<std::mutex> lock(session_mtx_);
      if (std::find(ready_session_ids_.begin(), ready_session_ids_.end(),
                    p_session_id) == ready_session_ids_.end()) {
        ready_session_ids_.push_back(p_session_id);
        newly_ready = true;
      }
      SessionReadiness &entry = readiness_[p_session_id];
      entry.extension_responded = true;
      entry.ready = true;
      entry.scene_ready = scene_ready;
      if (have_ready_body) {
        if (const game_develop_autopilot::util::JsonValue *bridge =
                ready_body.Find(std::string("csharp_bridge"))) {
          if (bridge->IsString())
            entry.csharp_bridge = bridge->GetString();
        }
      }
    }
    stop_hello_retry(p_session_id);
    if (have_ready_body) {
      std::string game_run_id;
      if (const auto *run = ready_body.Find(std::string("debugger_run_id")); run && run->IsString()) {
        game_run_id = run->GetString();
      } else if (const auto *legacy = ready_body.Find(std::string("log_session_id")); legacy && legacy->IsString()) {
        game_run_id = legacy->GetString();
      }
      game_develop_autopilot::DebuggerSessionIndex::instance().game_ready(p_session_id, game_run_id, scene_ready);
    }
    if (newly_ready) {
      game_develop_autopilot::runtime_ops::run_channel_self_check(p_session_id);
    }
    if (scene_ready && mark_session_scene_ready(p_session_id)) {
      game_develop_autopilot::runtime_ops::on_session_ready(p_session_id);
    }
    return true;
  }

  if (msg == std::string(game_develop_autopilot::GDA_MSG_RESPONSE)) {
    if (p_data.size() >= 1) {
      godot::String payload = p_data[0];
      game_develop_autopilot::runtime_ops::handle_game_response(
          std::string(payload.utf8().ptr()), p_session_id);
    }
    return true;
  }

  return false;
}

namespace {

game_develop_autopilot::util::JsonValue capture_note_for_empty_result() {
  return game_develop_autopilot::util::JsonValue(
      capture_session_active()
          ? "session active but the game reported no data — verify the game "
            "project loads the game-develop-autopilot extension and inspect "
            "the game process log"
          : "no active debug session — start a scene from the editor. "
            "Game errors, output and scene tree are "
            "fetched over the runtime channel (game must load the "
            "game-develop-autopilot extension)");
}

bool plugin_log_matches(const game_develop_autopilot::OperationEvent &entry,
                        const game_develop_autopilot::OperationFilter &filter) {
  if (entry.severity < filter.min_severity)
    return false;
  if (filter.category.has_value() && entry.category != *filter.category)
    return false;
  if (!filter.text.empty()) {
    const std::string haystack = entry.message + " " + entry.type + " " +
                                 entry.source + " " + entry.data.Dump();
    std::string lower_haystack = haystack;
    std::string lower_needle = filter.text;
    for (char &c : lower_haystack) {
      if (c >= 'A' && c <= 'Z')
        c = static_cast<char>(c - 'A' + 'a');
    }
    for (char &c : lower_needle) {
      if (c >= 'A' && c <= 'Z')
        c = static_cast<char>(c - 'A' + 'a');
    }
    if (lower_haystack.find(lower_needle) == std::string::npos)
      return false;
  }
  return true;
}
} // namespace

constexpr int64_t kMaxDebuggerLogLimit = 1024;

int64_t normalize_debugger_limit(const util::JsonValue *value, int64_t default_limit) {
  if (!value || !value->IsInt()) return default_limit;
  const int64_t limit = value->GetInt();
  if (limit < 0) return 0;
  if (limit > kMaxDebuggerLogLimit) return kMaxDebuggerLogLimit;
  return limit;
}

size_t count_error_lines_in_text(const std::string &text) {
  size_t count = 0;
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t end = text.find('\n', pos);
    const std::string line = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
    if (line.find("[ERROR]") != std::string::npos ||
        line.find("ERROR:") != std::string::npos)
      ++count;
    if (end == std::string::npos) break;
    pos = end + 1;
  }
  return count;
}

game_develop_autopilot::util::JsonValue handle_output_get_log(const game_develop_autopilot::util::JsonValue &args) {
  const int64_t limit = normalize_debugger_limit(args.Find("limit"), 50);
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  auto &archive = game_develop_autopilot::EditorOutputLog::instance();
  std::string text;
  size_t error_count = 0;
  if (archive.active()) {
    if (limit > 0) {
      const std::size_t max_bytes = static_cast<std::size_t>(limit) * 4096;
      text = archive.read_current(max_bytes);
      error_count = count_error_lines_in_text(text);
    }
    r["result"] = game_develop_autopilot::util::JsonValue(text);
    r["log_type"] = game_develop_autopilot::util::JsonValue("editor_output");
    r["segment_id"] = game_develop_autopilot::util::JsonValue(archive.segment_id());
    r["log_path"] = game_develop_autopilot::util::JsonValue(archive.output_path());
  } else {
    if (limit > 0) {
      const size_t capped = static_cast<size_t>(limit);
      text = DebuggerCapture::instance().get_log_text(capped);
      error_count = DebuggerCapture::instance().error_count(capped);
    }
    r["result"] = game_develop_autopilot::util::JsonValue(text);
    r["log_type"] = game_develop_autopilot::util::JsonValue("editor_output");
    r["log_path"] = game_develop_autopilot::util::JsonValue(archive.output_path());
  }
  r["error_count"] = game_develop_autopilot::util::JsonValue(
      static_cast<int64_t>(error_count));
  r["log_count"] = game_develop_autopilot::util::JsonValue(
      static_cast<int64_t>(DebuggerCapture::instance().log_count()));
  r["watermark"] = game_develop_autopilot::util::JsonValue(
      r["error_count"].GetInt() > 0 ? "errors_present" : "clean");
  return r;
}

game_develop_autopilot::util::JsonValue handle_plugin_log_get(const game_develop_autopilot::util::JsonValue &args) {
  using OperationLog = game_develop_autopilot::OperationLog;
  constexpr int64_t DEFAULT_LIMIT = 100;
  constexpr int64_t MAX_LIMIT = 1000;
  int64_t limit = DEFAULT_LIMIT;
  if (auto *l = args.Find("limit")) {
    if (!l->IsInt())
      return util::error_json("invalid parameter: limit must be an integer");
    limit = l->GetInt();
    if (limit > MAX_LIMIT)
      limit = MAX_LIMIT;
    if (limit < 0)
      limit = 0;
  }
  game_develop_autopilot::OperationFilter query;
  if (auto *l = args.Find("level")) {
    if (!l->IsString())
      return util::error_json("invalid parameter: level must be a string");
    if (!game_develop_autopilot::operation_parse_severity(l->GetString(),
                                                         &query.min_severity))
      return util::error_json(
          "invalid level '" + l->GetString() +
          "': expected one of debug, info, warning, error");
  }
  if (auto *c = args.Find("category")) {
    if (!c->IsString())
      return util::error_json("invalid parameter: category must be a string");
    game_develop_autopilot::OperationCategory category =
        game_develop_autopilot::OperationCategory::System;
    if (!game_develop_autopilot::operation_parse_category(c->GetString(),
                                                        &category))
      return util::error_json(
          "invalid category '" + c->GetString() +
          "': expected one of system, transport, operation, resource");
    query.category = category;
  }
  if (auto *f = args.Find("filter")) {
    if (!f->IsString())
      return util::error_json("invalid parameter: filter must be a string");
    query.text = f->GetString();
  }
  game_develop_autopilot::OperationLog &log = game_develop_autopilot::OperationLog::instance();
  std::vector<game_develop_autopilot::OperationEvent> entries;
  std::uint64_t next_index = log.next_sequence();
  if (auto *s = args.Find("since_index")) {
    if (!s->IsInt() || s->GetInt() < 0)
      return util::error_json(
          "invalid parameter: since_index must be a non-negative integer");
    const std::uint64_t since_index = static_cast<std::uint64_t>(s->GetInt());
    entries = log.query_from(since_index, &next_index);
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [&query](const auto &e) {
                                   return !plugin_log_matches(e, query);
                                 }),
                  entries.end());
    if (static_cast<int64_t>(entries.size()) > limit) {
      entries.resize(static_cast<size_t>(limit));
      next_index = entries.empty() ? since_index : entries.back().seq + 1;
    }
  } else {
    entries = log.query(query);
    if (static_cast<int64_t>(entries.size()) > limit) {
      entries.erase(entries.begin(),
                    entries.end() - static_cast<size_t>(limit));
    }
    if (!entries.empty())
      next_index = entries.back().seq + 1;
  }
  game_develop_autopilot::util::JsonValue arr(game_develop_autopilot::util::JsonValue::array_tag);
  for (const auto &entry : entries) {
    game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
    item["serial"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(entry.seq));
    item["seq"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(entry.seq));
    item["timestamp"] = game_develop_autopilot::util::JsonValue(
        game_develop_autopilot::OperationLog::format_utc(entry.ts_ms));
    item["level"] = game_develop_autopilot::util::JsonValue(
        game_develop_autopilot::operation_severity_name(entry.severity));
    item["category"] = game_develop_autopilot::util::JsonValue(
        game_develop_autopilot::operation_category_name(entry.category));
    item["type"] = game_develop_autopilot::util::JsonValue(entry.type);
    item["source"] = game_develop_autopilot::util::JsonValue(entry.source);
    item["message"] = game_develop_autopilot::util::JsonValue(entry.message);
    item["data"] = entry.data;
    if (!entry.request_id.empty())
      item["request_id"] = game_develop_autopilot::util::JsonValue(entry.request_id);
    if (!entry.task_id.empty())
      item["task_id"] = game_develop_autopilot::util::JsonValue(entry.task_id);
    if (!entry.cli_run_id.empty())
      item["cli_run_id"] = game_develop_autopilot::util::JsonValue(entry.cli_run_id);
    if (!entry.cli_project.empty())
      item["cli_project"] = game_develop_autopilot::util::JsonValue(entry.cli_project);
    arr.PushBack(std::move(item));
  }
  game_develop_autopilot::util::JsonValue result(game_develop_autopilot::util::JsonValue::object_tag);
  result["entries"] = std::move(arr);
  result["count"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(entries.size()));
  result["next_index"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(next_index));
  result["log_path"] = game_develop_autopilot::util::JsonValue(log.events_path());
  result["log_type"] = game_develop_autopilot::util::JsonValue("operations");
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = std::move(result);
  return r;
}

namespace {

std::vector<game_develop_autopilot::util::JsonValue> read_latest_debugger_run_events(std::string *out_path) {
  std::vector<game_develop_autopilot::util::JsonValue> events;
  const std::string root = game_develop_autopilot::util::current_project_root_path();
  if (root.empty()) return events;
  const std::filesystem::path runs_root = std::filesystem::u8path(root) / ".gda" / "logs" / "debugger" / "runs";
  std::error_code ec;
  std::filesystem::directory_iterator it(runs_root, ec);
  if (ec) return events;
  std::vector<std::string> names;
  for (const auto &entry : it) {
    std::error_code entry_ec;
    if (entry.is_directory(entry_ec) && !entry_ec) names.push_back(entry.path().filename().u8string());
  }
  if (names.empty()) return events;
  std::sort(names.begin(), names.end());
  const std::filesystem::path events_path = runs_root / names.back() / "events.jsonl";
  if (out_path) *out_path = events_path.u8string();
  std::ifstream in(events_path, std::ios::binary);
  if (!in) return events;
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    try {
      game_develop_autopilot::util::JsonValue doc = game_develop_autopilot::util::JsonValue::Parse(line);
      if (doc.IsObject()) events.push_back(std::move(doc));
    } catch (...) {
    }
  }
  return events;
}

std::string persisted_debugger_output_text(size_t limit, std::string *out_path) {
  const auto events = read_latest_debugger_run_events(out_path);
  std::vector<std::string> lines;
  for (const auto &event : events) {
    const auto *type = event.Find("type");
    if (!type || !type->IsString()) continue;
    const std::string t = type->GetString();
    if (t != "console.message" && t != "console.error") continue;
    const auto *msg = event.Find("message");
    if (msg && msg->IsString()) lines.push_back(msg->GetString());
  }
  const size_t keep = std::min(limit, lines.size());
  lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(keep));
  std::string out;
  for (const auto &line : lines) out += line + "\n";
  return out;
}

std::string persisted_debugger_errors_text(size_t limit, std::string *out_path) {
  const auto events = read_latest_debugger_run_events(out_path);
  std::vector<std::string> lines;
  for (const auto &event : events) {
    const auto *type = event.Find("type");
    if (!type || !type->IsString() || type->GetString() != "debugger.error") continue;
    const auto *sev = event.Find("severity");
    const auto *msg = event.Find("message");
    const auto *data = event.Find("data");
    std::string text = "[";
    text += sev && sev->IsString() ? sev->GetString() : "error";
    text += "] ";
    text += msg && msg->IsString() ? msg->GetString() : "game error";
    if (data && data->IsObject()) {
      const auto *file = data->Find("file");
      const auto *line = data->Find("line");
      const auto *func = data->Find("function");
      if (file && file->IsString() && !file->GetString().empty()) {
        text += " (" + file->GetString();
        if (line && line->IsInt()) text += ":" + std::to_string(line->GetInt());
        if (func && func->IsString() && !func->GetString().empty()) text += " @ " + func->GetString();
        text += ")";
      }
    }
    lines.push_back(text);
  }
  const size_t keep = std::min(limit, lines.size());
  lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(keep));
  std::string out;
  for (const auto &line : lines) out += line + "\n";
  return out;
}

} // namespace

game_develop_autopilot::util::JsonValue handle_debugger_get_errors(const game_develop_autopilot::util::JsonValue &args) {
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger errors called");
  const size_t limit = static_cast<size_t>(normalize_debugger_limit(args.Find("limit"), 20));
  bool grouped = false;
  if (auto *g = args.Find("group")) {
    if (!g->IsBool())
      return util::error_json("invalid parameter: group must be a boolean");
    grouped = g->GetBool();
  }
  int64_t since_seq = 0;
  bool has_since_seq = false;
  if (auto *s = args.Find("since_seq")) {
    if (!s->IsInt() || s->GetInt() < 0)
      return util::error_json(
          "invalid parameter: since_seq must be a non-negative integer");
    since_seq = s->GetInt();
    has_since_seq = true;
  }
  if (capture_session_active()) {
    game_develop_autopilot::util::JsonValue params(game_develop_autopilot::util::JsonValue::object_tag);
    params["limit"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(limit));
    if (grouped)
      params["group"] = game_develop_autopilot::util::JsonValue(true);
    if (has_since_seq)
      params["since_seq"] = game_develop_autopilot::util::JsonValue(since_seq);
    return runtime_ops::handle_gda_send("get_errors", params, 5000);
  }
  if (grouped) {
    game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
    game_develop_autopilot::util::JsonValue grouped_result(game_develop_autopilot::util::JsonValue::object_tag);
    grouped_result["grouped"] = game_develop_autopilot::util::JsonValue(true);
    grouped_result["groups"] = game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::array_tag);
    grouped_result["total_errors"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(0));
    grouped_result["total_groups"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(0));
    r["result"] = std::move(grouped_result);
    r["log_type"] = game_develop_autopilot::util::JsonValue("debugger_run");
    OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                              "debugger errors completed (grouped)");
    return r;
  }
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  std::string run_events_path;
  std::string errors_text = persisted_debugger_errors_text(limit, &run_events_path);
  if (errors_text.empty()) errors_text = DebuggerCapture::instance().get_errors_text(limit);
  r["result"] = game_develop_autopilot::util::JsonValue(errors_text);
  r["log_type"] = game_develop_autopilot::util::JsonValue("debugger_run");
  if (!run_events_path.empty()) r["log_path"] = game_develop_autopilot::util::JsonValue(run_events_path);
  if (errors_text.empty())
    r["note"] = capture_note_for_empty_result();
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger errors completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_debugger_get_output(const game_develop_autopilot::util::JsonValue &args) {
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger output called");
  const size_t limit = static_cast<size_t>(normalize_debugger_limit(args.Find("limit"), 50));
  if (capture_session_active()) {
    game_develop_autopilot::util::JsonValue params(game_develop_autopilot::util::JsonValue::object_tag);
    params["limit"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(limit));
    return runtime_ops::handle_gda_send("get_output", params, 5000);
  }
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  std::string run_events_path;
  std::string output_text = persisted_debugger_output_text(limit, &run_events_path);
  if (output_text.empty()) output_text = DebuggerCapture::instance().get_game_output_text(limit);
  r["result"] = game_develop_autopilot::util::JsonValue(output_text);
  r["log_type"] = game_develop_autopilot::util::JsonValue("debugger_run");
  if (!run_events_path.empty()) r["log_path"] = game_develop_autopilot::util::JsonValue(run_events_path);
  if (output_text.empty())
    r["note"] = capture_note_for_empty_result();
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger output completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_debugger_get_scene_tree(const game_develop_autopilot::util::JsonValue &) {
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger scene_tree called");
  if (capture_session_active()) {
    game_develop_autopilot::util::JsonValue params(game_develop_autopilot::util::JsonValue::object_tag);
    return runtime_ops::handle_gda_send("get_tree", params, 5000);
  }
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  std::string scene_tree_text =
      DebuggerCapture::instance().get_scene_tree_text();
  r["result"] = game_develop_autopilot::util::JsonValue(scene_tree_text);
  if (scene_tree_text.empty())
    r["note"] = capture_note_for_empty_result();
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger scene_tree completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_debugger_get_session_info(const game_develop_autopilot::util::JsonValue &) {
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger session_info called");
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] =
      game_develop_autopilot::util::JsonValue(DebuggerCapture::instance().get_session_info_text());
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger session_info completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_debugger_stream(const game_develop_autopilot::util::JsonValue &args) {
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger stream called");
  auto *ap = args.Find("action");
  if (!ap || !ap->IsString()) {
    return util::error_json("missing required parameter: action");
  }
  const std::string action = ap->GetString();
  std::string source;
  if (auto *sp = args.Find("source")) {
    if (!sp->IsString()) {
      return util::error_json("invalid parameter: source must be a string");
    }
    source = sp->GetString();
  }
  if (!source.empty() && source != "editor" && source != "game" &&
      source != "plugin") {
    return util::error_json(
        "invalid source '" + source +
        "': expected editor, game or plugin");
  }
  if (action == "log") {
    if (source == "plugin") {
      return handle_plugin_log_get(args);
    }
    if (source == "game") {
      return handle_debugger_get_output(args);
    }
    return handle_output_get_log(args);
  }
  if (action == "output") {
    if (source == "plugin" || source == "editor") {
      return util::error_json(
          "source '" + source +
          "' is not available for action 'output': use action 'log' with "
          "source 'editor' for the editor engine log, or source 'plugin' for "
          "the project journal buffer");
    }
    return handle_debugger_get_output(args);
  }
  if (action == "errors") {
    if (source == "plugin" || source == "editor") {
      return util::error_json(
          "source '" + source +
          "' is not available for action 'errors': use action 'log' with "
          "source 'editor' for the editor engine log, or source 'plugin' for "
          "the project journal buffer");
    }
    return handle_debugger_get_errors(args);
  }
  if (action == "session") {
    return handle_debugger_get_session_info(args);
  }
  return util::error_json("unknown action '" + action +
                          "': expected log, output, errors or session");
}

namespace {

game_develop_autopilot::util::JsonValue no_debugger_session_error() {
  game_develop_autopilot::util::JsonValue error(game_develop_autopilot::util::JsonValue::object_tag);
  error["error"] = game_develop_autopilot::util::JsonValue("no active debugger session");
  error["code"] = game_develop_autopilot::util::JsonValue("no_active_debugger_session");
  error["hint"] = game_develop_autopilot::util::JsonValue(
      "start a scene from the editor and retry");
  return error;
}

godot::Ref<godot::EditorDebuggerSession> find_active_debugger_session(
    int32_t *out_session_id, int32_t requested_id) {
  auto *plugin = DebugCapturePlugin::get_instance();
  if (!plugin)
    return {};
  for (int32_t id : plugin->get_session_ids()) {
    if (requested_id >= 0 && requested_id != id) continue;
    godot::Ref<godot::EditorDebuggerSession> session = plugin->get_session(id);
    if (session.is_valid() && session->is_active()) {
      if (out_session_id)
        *out_session_id = id;
      return session;
    }
  }
  return {};
}

game_develop_autopilot::util::JsonValue script_breakpoints_json(godot::ScriptEditor *script_editor) {
  godot::PackedStringArray raw = script_editor->get_breakpoints();
  game_develop_autopilot::util::JsonValue entries(game_develop_autopilot::util::JsonValue::array_tag);
  for (int i = 0; i < raw.size(); i++) {
    const godot::String entry = raw[i];
    game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
    item["raw"] = game_develop_autopilot::util::JsonValue(util::to_std(entry));
    const int colon = entry.rfind(":");
    if (colon > 0) {
      item["path"] = game_develop_autopilot::util::JsonValue(util::to_std(entry.substr(0, colon)));
      item["line"] = game_develop_autopilot::util::JsonValue(
          static_cast<int64_t>(entry.substr(colon + 1).to_int()));
      item["enabled"] = game_develop_autopilot::util::JsonValue(true);
    }
    entries.PushBack(std::move(item));
  }
  game_develop_autopilot::util::JsonValue payload(game_develop_autopilot::util::JsonValue::object_tag);
  payload["breakpoints"] = std::move(entries);
  payload["count"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(raw.size()));
  return payload;
}

} // namespace

game_develop_autopilot::util::JsonValue handle_debugger_breakpoints(const game_develop_autopilot::util::JsonValue &args) {
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger breakpoints called");
  auto *ap = args.Find("action");
  if (!ap || !ap->IsString()) {
    return util::error_json("missing required parameter: action");
  }
  const std::string action = ap->GetString();
  if (!util::godot_api_available()) return util::error_json("Godot unavailable");
  auto *editor = godot::EditorInterface::get_singleton();
  if (!editor) {
    return util::error_json("EditorInterface not available");
  }
  godot::ScriptEditor *script_editor = editor->get_script_editor();
  if (!script_editor) {
    return util::error_json("ScriptEditor not available");
  }
  if (action == "list") {
    game_develop_autopilot::util::JsonValue result(game_develop_autopilot::util::JsonValue::object_tag);
    result["result"] = script_breakpoints_json(script_editor);
    OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                              "debugger breakpoints list completed");
    return result;
  }
  if (action != "set" && action != "clear") {
    return util::error_json(
        "unknown action '" + action + "': expected list, set or clear");
  }
  auto *pp = args.Find("path");
  if (!pp || !pp->IsString() || pp->GetString().empty()) {
    return util::error_json(
        "missing required parameter: path (script res:// path)");
  }
  auto *lp = args.Find("line");
  if (!lp || !lp->IsInt() || lp->GetInt() < 1 || lp->GetInt() > INT32_MAX) {
    return util::error_json(
        "missing required parameter: line (1-based integer)");
  }
  const auto checked = util::normalize_project_path(pp->GetString(), false, false);
  if (!checked.valid() || checked.value.rfind("res://", 0) != 0)
    return util::error_json("breakpoint requires a project script path");
  const auto &path = checked.value;
  const auto *requested = args.Find("session_id");
  if (requested && (!requested->IsInt() || requested->GetInt() < 0 || requested->GetInt() > INT32_MAX))
    return util::error_json("invalid debugger session_id");
  const int64_t line = lp->GetInt();
  int32_t session_id = 0;
  godot::Ref<godot::EditorDebuggerSession> session =
      find_active_debugger_session(&session_id, requested ? static_cast<int32_t>(requested->GetInt()) : -1);
  if (session.is_null()) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Operation,
                              "debugger breakpoints " + action +
                                  " skipped: no active debugger session");
    return no_debugger_session_error();
  }
  const bool enabled = action == "set";
  session->set_breakpoint(godot::String(path.c_str()),
                          static_cast<int32_t>(line), enabled);
  game_develop_autopilot::util::JsonValue info = script_breakpoints_json(script_editor);
  info["path"] = game_develop_autopilot::util::JsonValue(path);
  info["line"] = game_develop_autopilot::util::JsonValue(line);
  info["enabled"] = game_develop_autopilot::util::JsonValue(enabled);
  info["session_id"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(session_id));
  game_develop_autopilot::util::JsonValue result(game_develop_autopilot::util::JsonValue::object_tag);
  result["result"] = std::move(info);
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "debugger breakpoints " + action + " completed: " +
                                path + ":" + std::to_string(line));
  return result;
}

SessionReadiness session_readiness(int32_t id) {
  auto *plugin = DebugCapturePlugin::get_instance();
  return plugin == nullptr ? SessionReadiness{} : plugin->readiness(id);
}

void register_classes() {
  godot::ClassDB::register_internal_class<OutputCaptureLogger>();
  godot::ClassDB::register_internal_class<DebugCapturePlugin>();
}

::godot::Ref<OutputCaptureLogger> create_output_logger() {
  ::godot::Ref<OutputCaptureLogger> logger;
  logger.instantiate();
  return logger;
}

::godot::Ref<DebugCapturePlugin> create_debug_plugin() {
  ::godot::Ref<DebugCapturePlugin> plugin;
  plugin.instantiate();
  DebugCapturePlugin::s_instance.store(plugin.ptr(), std::memory_order_release);
  return plugin;
}

} // namespace debugger_ops

} // namespace game_develop_autopilot
