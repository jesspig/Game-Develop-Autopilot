#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "util/json_value.hpp"

namespace game_develop_autopilot {

enum class LogSeverity { Debug, Info, Warning, Error };
enum class OperationCategory { System, Transport, Operation, Resource };

const char *operation_severity_name(LogSeverity severity);
const char *operation_category_name(OperationCategory category);
bool operation_parse_severity(std::string_view text, LogSeverity *out);
bool operation_parse_category(std::string_view text, OperationCategory *out);
std::string operation_truncate_utf8(const std::string &text, std::size_t max_bytes);
std::string operation_preview_json(const util::JsonValue &value, std::size_t max_chars);

struct OperationEvent {
  std::uint64_t seq = 0;
  std::int64_t ts_ms = 0;
  LogSeverity severity = LogSeverity::Info;
  OperationCategory category = OperationCategory::Operation;
  std::string type;
  std::string source;
  std::string message;
  std::string session_id;
  std::string request_id;
  std::string task_id;
  std::string trace_id;
  std::string span_id;
  std::string cli_run_id;
  std::string cli_project;
  std::optional<std::int64_t> duration_ms;
  util::JsonValue data = util::JsonValue(util::JsonValue::object_tag);
};

struct OperationFilter {
  LogSeverity min_severity = LogSeverity::Debug;
  std::optional<OperationCategory> category;
  std::string text;
  std::string type;
  std::string source;
  std::string request_id;
  std::string cli_run_id;
};

struct OperationContext {
  std::string request_id;
  std::string task_id;
  std::string trace_id;
  std::string span_id;
  std::string cli_run_id;
  std::string cli_project;
};

struct TraceIds {
  std::string trace_id;
  std::string span_id;
};

TraceIds parse_traceparent(std::string_view traceparent);
OperationContext current_operation_context();

class ScopedOperationContext {
public:
  explicit ScopedOperationContext(OperationContext context);
  ~ScopedOperationContext();
  ScopedOperationContext(const ScopedOperationContext &) = delete;
  ScopedOperationContext &operator=(const ScopedOperationContext &) = delete;

private:
  OperationContext previous_;
};

class OperationLog {
public:
  static constexpr std::size_t kRecentCapacity = 10000;

  static OperationLog &instance();
  OperationLog(const OperationLog &) = delete;
  OperationLog &operator=(const OperationLog &) = delete;

  bool initialize(const std::string &project_root);
  void shutdown();
  bool active() const;
  bool persistent() const;
  bool writer_failed() const;
  std::uint64_t dropped_events() const;

  std::string session_id() const;
  std::string log_root() const;
  std::string session_dir() const;
  std::string events_path() const;

  void write(OperationEvent event);
  void log(LogSeverity severity, OperationCategory category, const std::string &message);
  void log_detailed(LogSeverity severity, OperationCategory category, const std::string &summary, const std::string &detail);
  void log_typed(LogSeverity severity, OperationCategory category, const std::string &type, const std::string &source, const std::string &message, util::JsonValue data = util::JsonValue(util::JsonValue::object_tag));

  std::vector<OperationEvent> query_from(std::uint64_t since_seq, std::uint64_t *next_seq = nullptr) const;
  std::vector<OperationEvent> query_recent(std::size_t limit = 0) const;
  std::vector<OperationEvent> query(const OperationFilter &filter) const;
  std::array<std::size_t, 4> severity_counts() const;
  std::uint64_t next_sequence() const;
  void clear_memory();
  bool flush();

  static std::string to_json(const OperationEvent &event);
  static std::string format_utc(std::int64_t ts_ms);

private:
  OperationLog();
  ~OperationLog();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

std::string operation_truncate_utf8(const std::string &text, std::size_t max_bytes);
std::string operation_preview_json(const util::JsonValue &value, std::size_t max_chars);

} // namespace game_develop_autopilot
