#include "core/observability/debugger_run_log.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iterator>
#include <random>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include <version.hpp>

#include "core/observability/sanitize_policy.hpp"
#include "core/observability/log_rotation.hpp"
#include "core/observability/operation_log.hpp"
#include "core/path_util.hpp"

namespace game_develop_autopilot {

namespace {

using Json = util::JsonValue;

std::int64_t debugger_now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::int64_t debugger_pid() {
#ifdef _WIN32
  return static_cast<std::int64_t>(_getpid());
#else
  return static_cast<std::int64_t>(getpid());
#endif
}

std::string debugger_utc(std::int64_t ts_ms) {
  const std::time_t seconds = static_cast<std::time_t>(ts_ms / 1000);
  const int millis = static_cast<int>(ts_ms % 1000 + 1000) % 1000;
  std::tm tm{};
#ifdef _WIN32
  gmtime_s(&tm, &seconds);
#else
  gmtime_r(&seconds, &tm);
#endif
  char buf[40];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, millis);
  return std::string(buf);
}

std::string debugger_stamp(std::int64_t ts_ms) {
  const std::time_t seconds = static_cast<std::time_t>(ts_ms / 1000);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &seconds);
#else
  localtime_r(&seconds, &tm);
#endif
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%04d%02d%02d-%02d%02d%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
  return std::string(buf);
}

std::string debugger_random_hex8() {
  static std::mutex mutex;
  static std::random_device device;
  static std::uint64_t counter = 0;
  std::lock_guard<std::mutex> lock(mutex);
  std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^ device();
  value ^= ++counter * 0x9e3779b97f4a7c15ULL;
  char buf[9];
  std::snprintf(buf, sizeof(buf), "%08llx", static_cast<unsigned long long>(value));
  return std::string(buf, 8);
}

Json sanitize_data(Json data) {
  if (!data.IsObject()) {
    Json wrapped(Json::object_tag);
    wrapped["value"] = std::move(data);
    data = std::move(wrapped);
  }
  if (sanitize_policy::enabled()) {
    data = sanitize_policy::redact_sensitive_values(data).value;
  }
  return data;
}

} // namespace

struct DebuggerRunLog::Impl {
  mutable std::mutex mutex;
  std::string project_root;
  std::string log_root;
  std::string run_id;
  std::string run_dir;
  std::string events_path;
  std::ofstream out;
  std::uint64_t next_seq = 1;
  std::int64_t started_ms = 0;
  bool active = false;
  bool writer_failed = false;
  bool write_meta(bool complete);
  void log_event_locked(const char *severity, const std::string &type,
                        const std::string &message, Json data);
};

bool DebuggerRunLog::Impl::write_meta(bool complete) {
  if (run_dir.empty()) return true;
  Json meta(Json::object_tag);
  meta["schema_version"] = 1;
  meta["kind"] = "gda.debugger.run";
  meta["run_id"] = run_id;
  meta["project_root"] = project_root;
  meta["gda_version"] = GDA_VERSION;
  meta["pid"] = debugger_pid();
  meta["events_file"] = "events.jsonl";
  meta["started_at_ms"] = started_ms;
  meta["started_at"] = debugger_utc(started_ms);
  if (complete) {
    const std::int64_t ended_ms = debugger_now_ms();
    meta["ended_at_ms"] = ended_ms;
    meta["ended_at"] = debugger_utc(ended_ms);
    meta["event_count"] = static_cast<std::int64_t>(next_seq > 0 ? next_seq - 1 : 0);
    meta["complete"] = true;
  } else {
    meta["complete"] = false;
  }
  if (writer_failed) meta["writer_failed"] = true;
  bool ok = write_file_atomically(join_path(run_dir, "meta.json"), meta.Dump(2));
  if (!complete) {
    Json latest(Json::object_tag);
    latest["schema_version"] = 1;
    latest["kind"] = "gda.debugger.latest";
    latest["run_id"] = run_id;
    latest["pid"] = debugger_pid();
    latest["started_at_ms"] = started_ms;
    latest["path"] = std::string("runs/") + run_id;
    latest["events"] = std::string("runs/") + run_id + "/events.jsonl";
    const bool latest_ok =
        write_file_atomically(join_path(log_root, "latest.json"), latest.Dump(2));
    ok = ok && latest_ok;
  }
  if (!ok) {
    writer_failed = true;
  }
  return ok;
}

DebuggerRunLog::DebuggerRunLog() : impl_(std::make_unique<Impl>()) {}

DebuggerRunLog::~DebuggerRunLog() { shutdown(); }

DebuggerRunLog &DebuggerRunLog::instance() {
  static DebuggerRunLog log;
  return log;
}

bool DebuggerRunLog::initialize(const std::string &project_root) {
  Impl &d = *impl_;
  std::unique_lock<std::mutex> lock(d.mutex);
  if (d.active) return true;
  const std::string normalized = trim_path_trailing_separators(project_root);
  if (normalized.empty()) return false;
  const std::int64_t now = debugger_now_ms();
  d.project_root = normalized;
  d.log_root = join_path(join_path(normalized, ".gda"), "logs/debugger");
  d.run_id = debugger_stamp(now) + "-game-" + std::to_string(debugger_pid()) + "-" + debugger_random_hex8();
  d.run_dir = join_path(join_path(d.log_root, "runs"), d.run_id);
  std::error_code ec;
  std::filesystem::create_directories(to_fs_path(d.run_dir), ec);
  if (ec) return false;
  d.events_path = join_path(d.run_dir, "events.jsonl");
  d.out.clear();
  d.out.open(std::filesystem::u8path(d.events_path), std::ios::app | std::ios::binary);
  if (!d.out.is_open()) {
    d.writer_failed = true;
  }
  d.next_seq = 1;
  d.started_ms = now;
  d.active = true;
  d.writer_failed = false;
  d.write_meta(false);
  log_rotation::prune_segments(join_path(d.log_root, "runs"), d.run_dir);
  Json data(Json::object_tag);
  data["gda_version"] = GDA_VERSION;
  data["pid"] = debugger_pid();
  d.log_event_locked("info", "run.start", "Game debugger run started",
                     std::move(data));
  return true;
}

void DebuggerRunLog::shutdown() {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active) return;
  d.log_event_locked("info", "run.end", "Game debugger run ended",
                     Json(Json::object_tag));
  if (d.out.is_open()) {
    d.out.flush();
    d.out.close();
  }
  d.write_meta(true);
  d.active = false;
}

bool DebuggerRunLog::active() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->active;
}

std::string DebuggerRunLog::run_id() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->run_id;
}

std::string DebuggerRunLog::run_dir() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->run_dir;
}

std::string DebuggerRunLog::events_path() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->events_path;
}

std::string DebuggerRunLog::log_root() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->log_root;
}

void DebuggerRunLog::Impl::log_event_locked(const char *severity, const std::string &type,
                                            const std::string &message, Json data) {
  if (!active) return;
  if (!out.is_open()) {
    out.clear();
    out.open(std::filesystem::u8path(events_path), std::ios::app | std::ios::binary);
    if (!out.is_open()) {
      writer_failed = true;
      return;
    }
  }
  const bool was_failed = writer_failed;
  const std::int64_t now = debugger_now_ms();
  Json doc(Json::object_tag);
  doc["schema_version"] = 1;
  doc["kind"] = "gda.debugger.run";
  doc["seq"] = static_cast<std::int64_t>(next_seq++);
  doc["ts_ms"] = now;
  doc["ts"] = debugger_utc(now);
  doc["run_id"] = run_id;
  doc["game_run_id"] = run_id;
  doc["pid"] = debugger_pid();
  doc["severity"] = severity ? severity : "info";
  doc["type"] = type;
  doc["source"] = "game";
  doc["message"] = message.size() > 16384 ? operation_truncate_utf8(message, 16384) : message;
  doc["data"] = std::move(data);
  const std::string line = doc.Dump();
  out.write(line.data(), static_cast<std::streamsize>(line.size()));
  out.put('\n');
  out.flush();
  if (!out.good()) {
    writer_failed = true;
    out.clear();
    out.close();
    return;
  }
  if (was_failed) {
    writer_failed = false;
    write_meta(false);
  }
}

void DebuggerRunLog::log_event(const char *severity, const std::string &type, const std::string &message, Json data) {
  Impl &d = *impl_;
  data = sanitize_data(std::move(data));
  std::lock_guard<std::mutex> lock(d.mutex);
  d.log_event_locked(severity, type, message, std::move(data));
}

void DebuggerRunLog::log_message(bool is_error, const std::string &text) {
  Json data(Json::object_tag);
  data["stream"] = is_error ? "stderr" : "stdout";
  log_event(is_error ? "error" : "info", is_error ? "console.error" : "console.message", text, std::move(data));
}

void DebuggerRunLog::log_error(const std::string &message, Json data, bool warning) {
  log_event(warning ? "warning" : "error", "debugger.error", message, std::move(data));
}

bool DebuggerRunLog::flush() {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->out.is_open()) {
    impl_->out.flush();
    if (!impl_->out.good()) {
      impl_->writer_failed = true;
      return false;
    }
  }
  return !impl_->writer_failed;
}

struct DebuggerSessionIndex::Impl {
  mutable std::mutex mutex;
  std::string project_root;
  std::string log_root;
  std::string sessions_root;
  bool active = false;
  std::unordered_map<std::int32_t, std::string> records;
  void update_record_locked(std::int32_t id, const std::string &game_run_id, bool has_game, bool scene_ready);
};

void DebuggerSessionIndex::Impl::update_record_locked(std::int32_t id, const std::string &game_run_id, bool has_game, bool scene_ready) {
  auto it = records.find(id);
  std::string path;
  if (it == records.end()) {
    const std::int64_t now = debugger_now_ms();
    const std::string name = "editor-" + std::to_string(id) + "-" + debugger_stamp(now) + "-" + debugger_random_hex8() + ".json";
    path = join_path(sessions_root, name);
    Json record(Json::object_tag);
    record["schema_version"] = 1;
    record["kind"] = "gda.debugger.editor_session";
    record["debugger_session_id"] = static_cast<std::int64_t>(id);
    record["editor_pid"] = debugger_pid();
    record["project_root"] = project_root;
    record["gda_version"] = GDA_VERSION;
    record["started_at_ms"] = now;
    record["started_at"] = debugger_utc(now);
    record["status"] = "waiting_for_game";
    if (!write_file_atomically(path, record.Dump(2))) {
      OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                                   "Debugger session record write failed: " + path);
      return;
    }
    records[id] = path;
  } else {
    path = it->second;
  }
  if (!has_game) return;
  std::string text;
  bool read_ok = false;
  {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    read_ok = static_cast<bool>(in);
    if (read_ok) text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  if (!read_ok) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                                 "Debugger session record read failed: " + path);
    return;
  }
  Json record(Json::object_tag);
  try {
    Json parsed = Json::Parse(text);
    if (!parsed.IsObject()) {
      OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                                   "Debugger session record is not an object: " + path);
      return;
    }
    record = std::move(parsed);
  } catch (const std::exception &ex) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                                 "Debugger session record parse failed: " + path + ": " + ex.what());
    return;
  }
  record["game_run_id"] = game_run_id;
  record["scene_ready"] = scene_ready;
  record["status"] = "linked";
  record["linked_at_ms"] = debugger_now_ms();
  record["linked_at"] = debugger_utc(debugger_now_ms());
  if (!write_file_atomically(path, record.Dump(2))) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                                 "Debugger session link write failed: " + path);
    records.erase(id);
  }
}

DebuggerSessionIndex::DebuggerSessionIndex() : impl_(std::make_unique<Impl>()) {}
DebuggerSessionIndex::~DebuggerSessionIndex() = default;

DebuggerSessionIndex &DebuggerSessionIndex::instance() {
  static DebuggerSessionIndex index;
  return index;
}

bool DebuggerSessionIndex::initialize(const std::string &project_root) {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (d.active) return true;
  const std::string normalized = trim_path_trailing_separators(project_root);
  if (normalized.empty()) return false;
  d.project_root = normalized;
  d.log_root = join_path(join_path(normalized, ".gda"), "logs/debugger");
  d.sessions_root = join_path(d.log_root, "sessions");
  std::error_code ec;
  std::filesystem::create_directories(to_fs_path(d.sessions_root), ec);
  if (ec) return false;
  d.active = true;
  return true;
}

bool DebuggerSessionIndex::active() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->active;
}

std::string DebuggerSessionIndex::log_root() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->log_root;
}

void DebuggerSessionIndex::session_started(std::int32_t debugger_session_id) {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active) return;
  d.update_record_locked(debugger_session_id, std::string(), false, false);
}

void DebuggerSessionIndex::game_ready(std::int32_t debugger_session_id, const std::string &game_run_id, bool scene_ready) {
  if (game_run_id.empty()) return;
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active) return;
  d.update_record_locked(debugger_session_id, game_run_id, true, scene_ready);
}

std::string DebuggerSessionIndex::session_record_path(std::int32_t debugger_session_id) const {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  auto it = d.records.find(debugger_session_id);
  return it == d.records.end() ? std::string() : it->second;
}

} // namespace game_develop_autopilot
