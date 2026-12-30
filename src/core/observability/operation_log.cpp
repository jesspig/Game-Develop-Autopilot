#include "core/observability/operation_log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <random>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include <version.hpp>

#include "core/observability/log_rotation.hpp"
#include "core/observability/sanitize_policy.hpp"
#include "core/path_util.hpp"

namespace game_develop_autopilot {

namespace {

using Json = util::JsonValue;

std::int64_t log_now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

std::int64_t log_process_id() {
#ifdef _WIN32
  return static_cast<std::int64_t>(_getpid());
#else
  return static_cast<std::int64_t>(getpid());
#endif
}

std::string log_local_stamp(std::int64_t ts_ms) {
  const std::time_t seconds = static_cast<std::time_t>(ts_ms / 1000);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &seconds);
#else
  localtime_r(&seconds, &tm);
#endif
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%04d%02d%02d-%02d%02d%02d", tm.tm_year + 1900,
                tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
  return std::string(buf);
}

std::string log_random_hex8() {
  static std::mutex random_mutex;
  static std::random_device device;
  static std::uint64_t counter = 0;
  std::lock_guard<std::mutex> lock(random_mutex);
  std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^ device();
  value ^= ++counter * 0x9e3779b97f4a7c15ULL;
  char buf[9];
  std::snprintf(buf, sizeof(buf), "%08llx", static_cast<unsigned long long>(value));
  return std::string(buf, 8);
}

std::string log_lower_ascii(std::string text) {
  for (char &c : text) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return text;
}

bool log_contains_ci(const std::string &haystack, const std::string &needle) {
  if (needle.empty()) {
    return true;
  }
  return log_lower_ascii(haystack).find(log_lower_ascii(needle)) != std::string::npos;
}

bool log_is_hex(std::string_view text) {
  if (text.empty()) {
    return false;
  }
  for (char c : text) {
    const bool digit = c >= '0' && c <= '9';
    const bool lower = c >= 'a' && c <= 'f';
    const bool upper = c >= 'A' && c <= 'F';
    if (!digit && !lower && !upper) {
      return false;
    }
  }
  return true;
}

thread_local OperationContext g_operation_context;

} // namespace

const char *operation_severity_name(LogSeverity severity) {
  switch (severity) {
  case LogSeverity::Debug:
    return "debug";
  case LogSeverity::Info:
    return "info";
  case LogSeverity::Warning:
    return "warning";
  case LogSeverity::Error:
    return "error";
  }
  return "info";
}

const char *operation_category_name(OperationCategory category) {
  switch (category) {
  case OperationCategory::System:
    return "system";
  case OperationCategory::Transport:
    return "transport";
  case OperationCategory::Operation:
    return "operation";
  case OperationCategory::Resource:
    return "resource";
  }
  return "operation";
}

bool operation_parse_severity(std::string_view text, LogSeverity *out) {
  const std::string value = log_lower_ascii(std::string(text));
  LogSeverity parsed = LogSeverity::Info;
  if (value == "debug") {
    parsed = LogSeverity::Debug;
  } else if (value == "info") {
    parsed = LogSeverity::Info;
  } else if (value == "warning" || value == "warn") {
    parsed = LogSeverity::Warning;
  } else if (value == "error") {
    parsed = LogSeverity::Error;
  } else {
    return false;
  }
  if (out) {
    *out = parsed;
  }
  return true;
}

bool operation_parse_category(std::string_view text, OperationCategory *out) {
  const std::string value = log_lower_ascii(std::string(text));
  OperationCategory parsed = OperationCategory::Operation;
  if (value == "system") {
    parsed = OperationCategory::System;
  } else if (value == "transport") {
    parsed = OperationCategory::Transport;
  } else if (value == "operation" || value == "operations") {
    parsed = OperationCategory::Operation;
  } else if (value == "resource" || value == "resources") {
    parsed = OperationCategory::Resource;
  } else {
    return false;
  }
  if (out) {
    *out = parsed;
  }
  return true;
}

TraceIds parse_traceparent(std::string_view traceparent) {
  TraceIds ids;
  if (traceparent.size() != 55) {
    return ids;
  }
  const std::string version(traceparent.substr(0, 2));
  const char dash1 = traceparent[2];
  const std::string trace(traceparent.substr(3, 32));
  const char dash2 = traceparent[35];
  const std::string span(traceparent.substr(36, 16));
  const char dash3 = traceparent[52];
  if (version != "00" || dash1 != '-' || dash2 != '-' || dash3 != '-' ||
      !log_is_hex(trace) || !log_is_hex(span) ||
      trace.find_first_not_of('0') == std::string::npos ||
      span.find_first_not_of('0') == std::string::npos) {
    return ids;
  }
  ids.trace_id = trace;
  ids.span_id = span;
  return ids;
}

OperationContext current_operation_context() { return g_operation_context; }

ScopedOperationContext::ScopedOperationContext(OperationContext context)
    : previous_(g_operation_context) {
  g_operation_context = std::move(context);
}

ScopedOperationContext::~ScopedOperationContext() {
  g_operation_context = std::move(previous_);
}

struct OperationLog::Impl {
  mutable std::mutex mutex;
  std::deque<OperationEvent> recent;
  std::string project_root;
  std::string log_root;
  std::string session_id;
  std::string session_dir;
  std::string events_path;
  std::ofstream out;
  std::uint64_t next_seq = 1;
  std::int64_t started_at_ms = 0;
  bool active = false;
  bool writer_failed = false;

  bool write_metadata(bool ended, std::uint64_t event_count);
  void append_event_locked(OperationEvent event);
};

bool OperationLog::Impl::write_metadata(bool ended, std::uint64_t event_count) {
  if (session_dir.empty()) {
    return true;
  }
  Json meta(Json::object_tag);
  meta["schema_version"] = 1;
  meta["kind"] = "gda.operation.plugin";
  meta["side"] = "plugin";
  meta["session_id"] = session_id;
  meta["project_root"] = project_root;
  meta["gda_version"] = GDA_VERSION;
  meta["pid"] = log_process_id();
  meta["events_file"] = "events.jsonl";
  meta["started_at_ms"] = started_at_ms;
  meta["started_at"] = OperationLog::format_utc(started_at_ms);
  const bool failed = writer_failed;
  if (ended) {
    const std::int64_t ended_ms = log_now_ms();
    meta["ended_at_ms"] = ended_ms;
    meta["ended_at"] = OperationLog::format_utc(ended_ms);
    meta["event_count"] = static_cast<std::int64_t>(event_count);
    meta["complete"] = true;
  } else {
    meta["complete"] = false;
  }
  if (failed) {
    meta["writer_failed"] = true;
  }
  bool ok = write_file_atomically(join_path(session_dir, "meta.json"), meta.Dump(2));
  if (!ended) {
    Json latest(Json::object_tag);
    latest["schema_version"] = 1;
    latest["kind"] = "gda.operation.plugin";
    latest["session_id"] = session_id;
    latest["started_at_ms"] = started_at_ms;
    latest["path"] = std::string("sessions/") + session_id;
    latest["events"] = std::string("sessions/") + session_id + "/events.jsonl";
    const bool latest_ok =
        write_file_atomically(join_path(log_root, "latest.json"), latest.Dump(2));
    ok = ok && latest_ok;
  }
  if (!ok) {
    writer_failed = true;
  }
  return ok;
}

OperationLog::OperationLog() : impl_(std::make_unique<Impl>()) {}

OperationLog::~OperationLog() { shutdown(); }

OperationLog &OperationLog::instance() {
  static OperationLog log;
  return log;
}

bool OperationLog::initialize(const std::string &project_root) {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (d.active) {
    return !d.writer_failed;
  }
  const std::int64_t started_at = log_now_ms();
  const std::string normalized = trim_path_trailing_separators(project_root);
  if (normalized.empty()) {
    return false;
  }
  const std::string log_root = join_path(join_path(normalized, ".gda"), "logs/operations");
  const std::string session_id = log_local_stamp(started_at) + "-plugin-" +
                                 std::to_string(log_process_id()) + "-" + log_random_hex8();
  const std::string sessions_dir = join_path(log_root, "sessions");
  std::error_code ec;
  std::filesystem::create_directories(to_fs_path(sessions_dir), ec);
  if (!std::filesystem::is_directory(to_fs_path(sessions_dir), ec)) {
    return false;
  }
  const std::string session_dir = join_path(sessions_dir, session_id);
  std::filesystem::create_directories(to_fs_path(session_dir), ec);
  if (ec) {
    return false;
  }
  log_rotation::prune_segments(sessions_dir, session_dir);
  const std::string events_path = join_path(session_dir, "events.jsonl");
  std::ofstream probe(std::filesystem::u8path(events_path), std::ios::app | std::ios::binary);
  if (!probe.is_open()) {
    return false;
  }
  probe.close();
  d.project_root = normalized;
  d.log_root = log_root;
  d.session_id = session_id;
  d.session_dir = session_dir;
  d.events_path = events_path;
  d.started_at_ms = started_at;
  d.next_seq = 1;
  d.active = true;
  d.writer_failed = false;
  d.recent.clear();
  d.out.clear();
  d.out.open(std::filesystem::u8path(events_path), std::ios::app | std::ios::binary);
  if (!d.out.is_open()) {
    d.writer_failed = true;
    d.active = false;
    return false;
  }
  if (!d.write_metadata(false, 0)) {
    d.out.clear();
    d.out.close();
    d.active = false;
    return false;
  }
  OperationEvent start_event;
  start_event.severity = LogSeverity::Info;
  start_event.category = OperationCategory::System;
  start_event.type = "session.start";
  start_event.source = "plugin";
  start_event.message = "GDA plugin operation log started";
  start_event.data = Json(Json::object_tag);
  d.append_event_locked(std::move(start_event));
  return d.active && !d.writer_failed;
}

void OperationLog::shutdown() {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  if (!d.active) {
    return;
  }
  OperationEvent end_event;
  end_event.severity = LogSeverity::Info;
  end_event.category = OperationCategory::System;
  end_event.type = "session.end";
  end_event.source = "plugin";
  end_event.message = "GDA plugin operation log ended";
  end_event.data = Json(Json::object_tag);
  d.append_event_locked(std::move(end_event));
  if (d.out.is_open()) {
    d.out.flush();
    d.out.close();
  }
  d.write_metadata(true, d.next_seq > 0 ? d.next_seq - 1 : 0);
  d.active = false;
}

bool OperationLog::active() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->active;
}

bool OperationLog::persistent() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->active && !impl_->writer_failed;
}

bool OperationLog::writer_failed() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->writer_failed;
}

std::uint64_t OperationLog::dropped_events() const { return 0; }

std::string OperationLog::session_id() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->session_id;
}

std::string OperationLog::log_root() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->log_root;
}

std::string OperationLog::session_dir() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->session_dir;
}

std::string OperationLog::events_path() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->events_path;
}

void OperationLog::write(OperationEvent event) {
  const OperationContext context = g_operation_context;
  if (event.request_id.empty()) event.request_id = context.request_id;
  if (event.task_id.empty()) event.task_id = context.task_id;
  if (event.trace_id.empty()) event.trace_id = context.trace_id;
  if (event.span_id.empty()) event.span_id = context.span_id;
  if (event.cli_run_id.empty()) event.cli_run_id = context.cli_run_id;
  if (event.cli_project.empty()) event.cli_project = context.cli_project;
  event.ts_ms = event.ts_ms == 0 ? log_now_ms() : event.ts_ms;
  if (!event.data.IsObject()) {
    Json wrapped(Json::object_tag);
    wrapped["value"] = std::move(event.data);
    event.data = std::move(wrapped);
  }
  if (sanitize_policy::enabled()) {
    event.data = sanitize_policy::redact_sensitive_values(event.data).value;
  }
  if (event.message.size() > 16384) {
    event.message = operation_truncate_utf8(event.message, 16384);
  }
  if (event.type.empty()) event.type = "diagnostic";
  if (event.source.empty()) event.source = "plugin";
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  d.append_event_locked(std::move(event));
}

void OperationLog::Impl::append_event_locked(OperationEvent event) {
  if (!active) {
    return;
  }
  event.seq = next_seq++;
  event.session_id = session_id;
  recent.push_back(event);
  while (recent.size() > kRecentCapacity) {
    recent.pop_front();
  }
  if (out.is_open()) {
    const std::string line = to_json(event);
    out.write(line.data(), static_cast<std::streamsize>(line.size()));
    out.put('\n');
    out.flush();
    if (!out.good()) {
      writer_failed = true;
      out.clear();
      out.close();
    }
  } else {
    writer_failed = true;
  }
}

void OperationLog::log(LogSeverity severity, OperationCategory category, const std::string &message) {
  log_typed(severity, category, "diagnostic", "plugin", message, Json(Json::object_tag));
}

void OperationLog::log_detailed(LogSeverity severity, OperationCategory category, const std::string &summary, const std::string &detail) {
  Json data(Json::object_tag);
  data["detail"] = operation_truncate_utf8(detail, 8192);
  log_typed(severity, category, "diagnostic", "plugin", summary, std::move(data));
}

void OperationLog::log_typed(LogSeverity severity, OperationCategory category, const std::string &type, const std::string &source, const std::string &message, Json data) {
  OperationEvent event;
  event.severity = severity;
  event.category = category;
  event.type = type;
  event.source = source;
  event.message = message;
  event.data = std::move(data);
  write(std::move(event));
}

std::vector<OperationEvent> OperationLog::query_from(std::uint64_t since_seq, std::uint64_t *next_seq) const {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  std::vector<OperationEvent> out;
  for (const OperationEvent &event : d.recent) {
    if (event.seq >= since_seq) out.push_back(event);
  }
  if (next_seq) *next_seq = d.next_seq;
  return out;
}

std::vector<OperationEvent> OperationLog::query_recent(std::size_t limit) const {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  const std::size_t count = limit == 0 || limit >= d.recent.size() ? d.recent.size() : limit;
  return std::vector<OperationEvent>(d.recent.begin() + static_cast<std::ptrdiff_t>(d.recent.size() - count), d.recent.end());
}

std::vector<OperationEvent> OperationLog::query(const OperationFilter &filter) const {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  std::vector<OperationEvent> out;
  for (const OperationEvent &event : d.recent) {
    if (event.severity < filter.min_severity) continue;
    if (filter.category && event.category != *filter.category) continue;
    if (!filter.type.empty() && event.type != filter.type) continue;
    if (!filter.source.empty() && event.source != filter.source) continue;
    if (!filter.request_id.empty() && !log_contains_ci(event.request_id, filter.request_id)) continue;
    if (!filter.cli_run_id.empty() && !log_contains_ci(event.cli_run_id, filter.cli_run_id)) continue;
    if (!filter.text.empty()) {
      const bool matched = log_contains_ci(event.message, filter.text) || log_contains_ci(event.type, filter.text) ||
                           log_contains_ci(event.source, filter.text) || log_contains_ci(event.request_id, filter.text) ||
                           log_contains_ci(event.task_id, filter.text) || log_contains_ci(event.cli_run_id, filter.text) ||
                           log_contains_ci(event.data.Dump(), filter.text);
      if (!matched) continue;
    }
    out.push_back(event);
  }
  return out;
}

std::array<std::size_t, 4> OperationLog::severity_counts() const {
  Impl &d = *impl_;
  std::lock_guard<std::mutex> lock(d.mutex);
  std::array<std::size_t, 4> counts{0, 0, 0, 0};
  for (const OperationEvent &event : d.recent) {
    const int index = static_cast<int>(event.severity);
    if (index >= 0 && index < 4) ++counts[static_cast<std::size_t>(index)];
  }
  return counts;
}

std::uint64_t OperationLog::next_sequence() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->next_seq;
}

void OperationLog::clear_memory() {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  impl_->recent.clear();
}

bool OperationLog::flush() {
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

std::string OperationLog::format_utc(std::int64_t ts_ms) {
  const std::time_t seconds = static_cast<std::time_t>(ts_ms / 1000);
  const int millis = static_cast<int>(ts_ms % 1000 + 1000) % 1000;
  std::tm tm{};
#ifdef _WIN32
  gmtime_s(&tm, &seconds);
#else
  gmtime_r(&seconds, &tm);
#endif
  char buf[40];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec, millis);
  return std::string(buf);
}

std::string OperationLog::to_json(const OperationEvent &event) {
  Json doc(Json::object_tag);
  doc["schema_version"] = 1;
  doc["kind"] = "gda.operation.plugin";
  doc["seq"] = static_cast<std::int64_t>(event.seq);
  doc["ts_ms"] = event.ts_ms;
  doc["ts"] = format_utc(event.ts_ms);
  doc["session_id"] = event.session_id;
  doc["role"] = "editor";
  doc["severity"] = operation_severity_name(event.severity);
  doc["category"] = operation_category_name(event.category);
  doc["type"] = event.type;
  doc["source"] = event.source;
  doc["message"] = event.message;
  if (!event.request_id.empty()) doc["request_id"] = event.request_id;
  if (!event.task_id.empty()) doc["task_id"] = event.task_id;
  if (!event.trace_id.empty()) doc["trace_id"] = event.trace_id;
  if (!event.span_id.empty()) doc["span_id"] = event.span_id;
  if (!event.cli_run_id.empty()) doc["cli_run_id"] = event.cli_run_id;
  if (!event.cli_project.empty()) doc["cli_project"] = event.cli_project;
  if (event.duration_ms.has_value()) doc["duration_ms"] = *event.duration_ms;
  if (event.data.IsObject()) doc["data"] = event.data;
  else {
    Json data(Json::object_tag);
    data["value"] = event.data;
    doc["data"] = std::move(data);
  }
  return doc.Dump();
}

std::string operation_truncate_utf8(const std::string &text, std::size_t max_bytes) {
  if (text.size() <= max_bytes) return text;
  std::size_t cut = max_bytes;
  while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U) --cut;
  return text.substr(0, cut) + "...";
}

std::string operation_preview_json(const util::JsonValue &value, std::size_t max_chars) {
  if (value.IsString()) return operation_truncate_utf8(value.GetString(), max_chars);
  if (value.IsNull()) return "null";
  const auto measured = value.MeasureDump();
  if (measured.size > max_chars * 16 + 1024) return "<json omitted: " + std::to_string(measured.size) + " bytes>";
  return operation_truncate_utf8(value.Dump(), max_chars);
}

} // namespace game_develop_autopilot
