#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace services {
namespace journal {

struct CliLogDataEntry {
  std::string key;
  std::string value;
};

class CliOperationLog {
 public:
  static CliOperationLog& instance();

  bool enabled() const;
  const std::string& run_id() const;
  const std::string& project_root() const;
  void reset();
  bool begin(const std::string& project_root, const std::vector<std::string>& argv);
  bool begin_at(const std::string& project_root, const std::vector<std::string>& argv);
  void end(int exit_code);

  void event(std::string_view type, std::string_view message, std::string_view severity,
             const std::vector<CliLogDataEntry>& data = {});
  void event(std::string_view type, std::string_view message, std::string_view severity,
             const gda::cli::model::JsonValue& data);
  void request_prepared(std::string_view request_id, std::string_view method, int timeout_millis);
  void target_resolved(std::string_view target_project, std::string_view instance_id,
                       std::string_view chain, bool ok, std::string_view message);
  void connection_failed(std::string_view message);
  void auth_failed(std::string_view message);
  void request_outcome(std::string_view request_id, std::string_view outcome,
                       bool request_sent, std::int64_t duration_ms,
                       std::string_view message, std::string_view task_id = {});

 private:
  CliOperationLog() = default;
  void append_event(std::string_view type, std::string_view message, std::string_view severity,
                    std::string_view request_id, std::string_view task_id,
                    std::int64_t duration_ms, const std::vector<CliLogDataEntry>& data);
  void write_meta(int exit_code, bool complete);
  void write_latest();

  bool enabled_ = false;
  std::string run_id_;
  std::string project_root_;
  std::string log_dir_;
  std::string run_dir_;
  std::string events_path_;
  std::string meta_path_;
  std::string latest_path_;
  std::uint64_t seq_ = 0;
  std::int64_t started_ms_ = 0;
  int exit_code_ = 0;
  bool ended_ = false;
  mutable std::recursive_mutex mutex_;
};

class CliLogScope {
 public:
  CliLogScope(const std::string& project_root, const std::vector<std::string>& argv,
              bool enabled = true)
      : enabled_(enabled) {
    if (enabled_) CliOperationLog::instance().begin(project_root, argv);
    else CliOperationLog::instance().reset();
  }
  ~CliLogScope() {
    if (enabled_) CliOperationLog::instance().end(exit_code_);
  }
  void set_exit_code(int code) { exit_code_ = code; }
  int finish(int code) { exit_code_ = code; return code; }

 private:
  int exit_code_ = 0;
  bool enabled_ = true;
};

std::string make_cli_run_id();
std::string make_request_id(const std::string& cli_run_id, std::uint64_t sequence);
std::string sanitize_log_text(std::string_view text, std::size_t limit = 256);

}  // namespace journal
}  // namespace services
}  // namespace cli
}  // namespace gda

