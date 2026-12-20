#pragma once

#include <cstdint>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "util/json_value.hpp"

namespace game_develop_autopilot {

class DebuggerRunLog {
public:
  static DebuggerRunLog &instance();
  DebuggerRunLog(const DebuggerRunLog &) = delete;
  DebuggerRunLog &operator=(const DebuggerRunLog &) = delete;

  bool initialize(const std::string &project_root);
  void shutdown();
  bool active() const;
  std::string run_id() const;
  std::string run_dir() const;
  std::string events_path() const;
  std::string log_root() const;

  void log_event(const char *severity, const std::string &type, const std::string &message, util::JsonValue data = util::JsonValue(util::JsonValue::object_tag));
  void log_message(bool is_error, const std::string &text);
  void log_error(const std::string &message, util::JsonValue data, bool warning = false);
  bool flush();

private:
  DebuggerRunLog();
  ~DebuggerRunLog();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class DebuggerSessionIndex {
public:
  static DebuggerSessionIndex &instance();
  DebuggerSessionIndex(const DebuggerSessionIndex &) = delete;
  DebuggerSessionIndex &operator=(const DebuggerSessionIndex &) = delete;

  bool initialize(const std::string &project_root);
  bool active() const;
  std::string log_root() const;
  void session_started(std::int32_t debugger_session_id);
  void game_ready(std::int32_t debugger_session_id, const std::string &game_run_id, bool scene_ready);
  std::string session_record_path(std::int32_t debugger_session_id) const;

private:
  DebuggerSessionIndex();
  ~DebuggerSessionIndex();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace game_develop_autopilot
