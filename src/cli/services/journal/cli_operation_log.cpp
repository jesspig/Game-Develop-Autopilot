#include "services/journal/cli_operation_log.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/observability/sanitize_policy.hpp"
#include "model/json_text.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/target/installation.hpp"
#include "spec/composed_tokens.hpp"
#include "spec/flag_types.hpp"
#include "spec/global_flags.hpp"

namespace gda {
namespace cli {
namespace services {
namespace journal {
namespace {

using gda::cli::model::JsonValue;

constexpr std::size_t kMaxText = 256;
constexpr std::size_t kMaxArgv = 64;
constexpr std::size_t kMaxArgText = 512;
constexpr std::size_t kRotationMaxFiles = 24;
constexpr std::int64_t kRotationMaxBytes = 2LL * 1024LL * 1024LL * 1024LL;
constexpr std::size_t kMaxEventsBytes = 2u * 1024u * 1024u;

std::string quote(std::string_view text) {
  std::string out;
  json::append_string(out, text);
  return out;
}

bool sensitive_key(std::string_view key) {
  return game_develop_autopilot::sanitize_policy::is_sensitive_key(key);
}

std::string redact_value(std::string_view key, std::string_view value) {
  if (sensitive_key(key)) return "[redacted]";
  return sanitize_log_text(value, kMaxArgText);
}

void redact_json_tree(JsonValue& value) {
  if (value.is_object()) {
    for (auto& member : value.members()) {
      if (sensitive_key(member.first)) member.second = JsonValue::string("[redacted]");
      else redact_json_tree(member.second);
    }
    return;
  }
  if (value.is_array()) {
    for (auto& item : value.items()) redact_json_tree(item);
  }
}

std::string redact_json_args(std::string_view text) {
  JsonValue doc;
  std::string error;
  if (!model::parse_json(std::string(text), doc, error) || (!doc.is_object() && !doc.is_array())) {
    return "[redacted]";
  }
  redact_json_tree(doc);
  return sanitize_log_text(doc.dump_compact(), kMaxArgText);
}

std::string redact_json_value(std::string_view text) {
  JsonValue doc;
  std::string error;
  if (model::parse_json(std::string(text), doc, error) && (doc.is_object() || doc.is_array())) {
    redact_json_tree(doc);
    return sanitize_log_text(doc.dump_compact(), kMaxArgText);
  }
  return sanitize_log_text(text, kMaxArgText);
}

std::string lower_ascii(std::string_view text) {
  std::string out(text);
  for (char& ch : out) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  return out;
}

std::string redact_argument(std::string_view name, std::string_view value, bool sensitive_property) {
  if (sensitive_key(name)) return "[redacted]";
  const std::string lowered = lower_ascii(name);
  if (lowered == "--value") return sensitive_property ? std::string("[redacted]") : redact_json_value(value);
  if (lowered == "--args") return redact_json_args(value);
  return sanitize_log_text(value, kMaxArgText);
}

bool takes_separate_value(std::string_view name) {
  if (name.rfind("--", 0) != 0) return false;
  if (name == "--batch") return false;
  const std::string_view key = name.substr(2);
  for (const auto& flag : gda::cli::spec::composed_flags) {
    if (flag.name == key) return flag.role != gda::cli::spec::FlagRole::Confirm;
  }
  gda::cli::spec::FlagType type = gda::cli::spec::FlagType::kString;
  if (gda::cli::spec::global_flag_type(name, type)) return type != gda::cli::spec::FlagType::kBoolean;
  return true;
}

struct LogArgument {
  std::string name;
  std::string value;
  bool paired = false;
};

bool looks_like_flag_value(std::string_view value) {
  if (value.empty() || value.rfind("--", 0) == 0) return false;
  if (value.size() >= 2 && value[0] == '-' &&
      (std::isdigit(static_cast<unsigned char>(value[1])) || value[1] == '.')) {
    return true;
  }
  return value.front() != '-';
}

std::string random_hex(std::size_t bytes);

std::vector<LogArgument> tokenize_arguments(const std::vector<std::string>& argv) {
  std::vector<LogArgument> tokens;
  for (std::size_t index = 1; index < argv.size(); ++index) {
    const std::string& token = argv[index];
    if (token.rfind("--", 0) == 0) {
      const std::size_t eq = token.find('=');
      if (eq != std::string::npos) {
        tokens.push_back({token.substr(0, eq), token.substr(eq + 1), true});
        continue;
      }
      if (takes_separate_value(token) && index + 1 < argv.size() &&
          looks_like_flag_value(argv[index + 1])) {
        tokens.push_back({token, argv[index + 1], true});
        ++index;
        continue;
      }
      tokens.push_back({token, {}, false});
      continue;
    }
    tokens.push_back({std::string(), token, false});
  }
  return tokens;
}

bool write_atomically(const std::string& path, const std::string& text) {
  const std::string temp = path + "." + std::to_string(platform::process_current_pid()) + "." +
                           random_hex(8) + ".tmp";
  std::string error;
  if (!platform::fs_write_file(temp, text, error)) {
    std::string remove_error;
    platform::fs_remove_file(temp, remove_error);
    return false;
  }
  if (!platform::fs_rename(temp, path, error)) {
    std::string remove_error;
    platform::fs_remove_file(temp, remove_error);
    return false;
  }
  return true;
}

std::string command_token(const std::vector<std::string>& argv, std::size_t start) {
  for (std::size_t index = start; index < argv.size(); ++index) {
    const std::string& token = argv[index];
    if (token.rfind("--", 0) == 0) {
      const std::size_t eq = token.find('=');
      if (eq != std::string::npos) continue;
      if (takes_separate_value(token) && index + 1 < argv.size() &&
          looks_like_flag_value(argv[index + 1])) {
        ++index;
      }
      continue;
    }
    if (!token.empty() && token[0] == '-') continue;
    return sanitize_log_text(token, kMaxArgText);
  }
  return std::string();
}

struct RunEntry {
  std::string path;
  std::string name;
  std::int64_t modified = 0;
  std::int64_t bytes = 0;
};

bool prune_runs(const std::string& runs_root, const std::string& active_run_dir, std::string& error) {
  std::vector<std::string> names;
  error.clear();
  if (!platform::fs_list_directory(runs_root, names, error)) return false;
  std::vector<RunEntry> entries;
  for (const auto& name : names) {
    const std::string dir = platform::path_join(runs_root, name);
    if (!platform::fs_is_directory(dir) || dir == active_run_dir) continue;
    RunEntry entry;
    entry.name = name;
    entry.path = dir;
    platform::fs_file_mtime_millis(dir, entry.modified);
    std::vector<std::string> files;
    if (!platform::fs_list_directory(dir, files, error)) {
      entry.bytes = kRotationMaxBytes;
    } else {
      for (const std::string& file : files) {
        const std::string full = platform::path_join(dir, file);
        if (platform::fs_is_directory(full)) continue;
        std::int64_t file_mtime = 0;
        if (platform::fs_file_mtime_millis(full, file_mtime) && file_mtime > entry.modified) {
          entry.modified = file_mtime;
        }
        std::string content;
        if (!platform::fs_read_file(full, content, error)) {
          entry.bytes += kRotationMaxBytes;
        } else {
          entry.bytes += static_cast<std::int64_t>(content.size());
        }
      }
    }
    entries.push_back(std::move(entry));
  }
  std::sort(entries.begin(), entries.end(), [](const RunEntry& a, const RunEntry& b) {
    if (a.modified != b.modified) return a.modified < b.modified;
    return a.name < b.name;
  });
  std::int64_t total = 0;
  for (const auto& entry : entries) total += entry.bytes;
  std::size_t count = entries.size();
  for (const auto& entry : entries) {
    if (count <= kRotationMaxFiles - 1 && total <= kRotationMaxBytes) break;
    std::string remove_error;
    if (platform::fs_remove_tree(entry.path, remove_error)) {
      total -= entry.bytes;
      --count;
    }
  }
  return true;
}

std::string random_hex(std::size_t bytes) {
  std::vector<unsigned char> buffer(bytes);
  if (!platform::crypto_random_bytes(buffer.data(), buffer.size())) return std::string();
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(bytes * 2);
  for (const unsigned char value : buffer) {
    out.push_back(kDigits[(value >> 4) & 0xF]);
    out.push_back(kDigits[value & 0xF]);
  }
  return out;
}

}  // namespace

std::string make_cli_run_id() {
  const std::string pid = std::to_string(platform::process_current_pid());
  std::string millis = std::to_string(platform::clock_now_millis());
  if (millis.size() < 13) millis.insert(0, 13 - millis.size(), '0');
  const std::string random = random_hex(8);
  if (random.empty()) return std::string();
  const std::string id = "run-" + millis + "-" + pid + "-" + random;
  return id.size() <= 128 ? id : id.substr(0, 128);
}

std::string make_request_id(const std::string& cli_run_id, std::uint64_t sequence) {
  const std::string prefix = cli_run_id.empty() ? std::string("cli") : cli_run_id;
  const std::string id = prefix + "-req-" + std::to_string(sequence);
  return id.size() <= 128 ? id : id.substr(0, 128);
}

std::string sanitize_log_text(std::string_view text, std::size_t limit) {
  std::string out;
  out.reserve(std::min(text.size(), limit));
  bool truncated = false;
  for (const char ch : text) {
    const unsigned char value = static_cast<unsigned char>(ch);
    if (value < 0x20) {
      if (out.size() + 6 > limit) { truncated = true; break; }
      out += "\\u00";
      constexpr char kHex[] = "0123456789abcdef";
      out.push_back(kHex[(value >> 4) & 0xF]);
      out.push_back(kHex[value & 0xF]);
      continue;
    }
    if (out.size() >= limit) { truncated = true; break; }
    out.push_back(ch);
  }
  if (truncated) {
    if (out.size() + 2 <= limit) {
      out += "..";
    } else if (out.size() >= 2) {
      out[out.size() - 1] = '.';
      out[out.size() - 2] = '.';
    }
  }
  return out;
}

CliOperationLog& CliOperationLog::instance() {
  static CliOperationLog log;
  return log;
}

bool CliOperationLog::enabled() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return enabled_;
}

const std::string& CliOperationLog::run_id() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return run_id_;
}

const std::string& CliOperationLog::project_root() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return project_root_;
}

void CliOperationLog::reset() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  enabled_ = false;
  run_id_.clear();
  project_root_.clear();
  log_dir_.clear();
  run_dir_.clear();
  events_path_.clear();
  meta_path_.clear();
  latest_path_.clear();
  seq_ = 0;
  started_ms_ = 0;
  exit_code_ = 0;
  ended_ = false;
}

bool CliOperationLog::begin(const std::string& project_root, const std::vector<std::string>& argv) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  reset();
  const auto installation = services::target::executable_installation();
  if (!installation.project_local || !installation.error.empty()) return false;
  if (project_root.empty() ||
      platform::path_key(project_root) != platform::path_key(installation.project_root)) {
    return false;
  }
  return begin_at(project_root, argv);
}

bool CliOperationLog::begin_at(const std::string& project_root, const std::vector<std::string>& argv) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  reset();
  if (project_root.empty()) return false;
  project_root_ = project_root;
  log_dir_ = platform::path_join(platform::path_join(project_root_, ".gda"), "logs");
  run_id_ = make_cli_run_id();
  if (run_id_.empty()) return false;
  const std::string operations = platform::path_join(platform::path_join(log_dir_, "cli"), "operations");
  run_dir_ = platform::path_join(platform::path_join(operations, "runs"), run_id_);
  events_path_ = platform::path_join(run_dir_, "events.jsonl");
  meta_path_ = platform::path_join(run_dir_, "meta.json");
  latest_path_ = platform::path_join(platform::path_join(log_dir_, "cli"), "latest.json");
  std::string error;
  if (!platform::fs_make_directories(run_dir_, error)) return false;
  if (!prune_runs(platform::path_join(operations, "runs"), run_dir_, error)) return false;
  enabled_ = true;
  started_ms_ = platform::clock_now_millis();

  JsonValue data = JsonValue::object();
  const std::vector<LogArgument> tokens = tokenize_arguments(argv);
  bool saw_property = false;
  bool sensitive_property = false;
  for (const auto& token : tokens) {
    if (token.name == "--property" && token.paired) {
      saw_property = true;
      if (sensitive_key(token.value)) sensitive_property = true;
    }
  }
  const bool redact_values = !saw_property || sensitive_property;
  JsonValue args = JsonValue::array();
  JsonValue flags = JsonValue::array();
  for (std::size_t i = 0; i < tokens.size() && i < kMaxArgv; ++i) {
    const auto& token = tokens[i];
    if (token.name.empty()) {
      args.push(JsonValue::string(sanitize_log_text(token.value, kMaxArgText)));
      continue;
    }
    flags.push(JsonValue::string(sanitize_log_text(token.name, 64)));
    if (token.paired) {
      args.push(JsonValue::string(redact_argument(token.name, token.value, redact_values)));
    } else {
      args.push(JsonValue::string(sanitize_log_text(token.name, kMaxArgText)));
    }
  }
  data.set("argv", std::move(args));
  data.set("flags", std::move(flags));
  data.set("command", JsonValue::string(argv.size() > 1 ? command_token(argv, 1) : (argv.empty() ? std::string() : sanitize_log_text(argv.front(), kMaxArgText))));
  event("cli.command", "cli command started", "info", data);
  write_meta(0, false);
  return true;
}

void CliOperationLog::end(int exit_code) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!enabled_) return;
  exit_code_ = exit_code;
  ended_ = true;
  JsonValue data = JsonValue::object();
  data.set("exit_code", JsonValue::integer(static_cast<std::int64_t>(exit_code)));
  data.set("duration_ms", JsonValue::integer(platform::clock_now_millis() - started_ms_));
  event("cli.result", "cli command ended", exit_code == 0 ? "info" : "error", data);
  write_meta(exit_code, true);
}

void CliOperationLog::event(std::string_view type, std::string_view message, std::string_view severity,
                            const std::vector<CliLogDataEntry>& data) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  append_event(type, message, severity, {}, {}, 0, data);
}

void CliOperationLog::event(std::string_view type, std::string_view message, std::string_view severity,
                            const JsonValue& data) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<CliLogDataEntry> entries;
  if (data.is_object()) {
    for (const auto& member : data.members()) {
      entries.push_back({member.first, member.second.is_string() ? member.second.as_string() : member.second.dump_compact()});
    }
  }
  append_event(type, message, severity, {}, {}, 0, entries);
}

void CliOperationLog::request_prepared(std::string_view request_id, std::string_view method, int timeout_millis) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::vector<CliLogDataEntry> data = {{"request_id", std::string(request_id)},
                                             {"method", std::string(method)},
                                             {"timeout_ms", std::to_string(timeout_millis)}};
  append_event("request.prepared", "native request prepared", "info", request_id, {}, 0, data);
}

void CliOperationLog::target_resolved(std::string_view target_project, std::string_view instance_id,
                                      std::string_view chain, bool ok, std::string_view message) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const std::vector<CliLogDataEntry> data = {{"target_project", std::string(target_project)},
                                             {"instance_id", std::string(instance_id)},
                                             {"chain", std::string(chain)}};
  append_event(ok ? "target.resolved" : "target.failed", message, ok ? "info" : "error", {}, {}, 0, data);
}

void CliOperationLog::connection_failed(std::string_view message) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  append_event("connection.failed", message, "error", {}, {}, 0, {});
}

void CliOperationLog::auth_failed(std::string_view message) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  append_event("auth.failed", message, "error", {}, {}, 0, {});
}

void CliOperationLog::request_outcome(std::string_view request_id, std::string_view outcome,
                                      bool request_sent, std::int64_t duration_ms,
                                      std::string_view message, std::string_view task_id) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<CliLogDataEntry> data = {{"outcome", std::string(outcome)},
                                       {"request_sent", request_sent ? "true" : "false"}};
  if (!message.empty()) data.push_back({"message", sanitize_log_text(message)});
  append_event("request.outcome", message, outcome == "completed" ? "info" : "error", request_id,
               task_id, duration_ms, data);
}

void CliOperationLog::append_event(std::string_view type, std::string_view message, std::string_view severity,
                                   std::string_view request_id, std::string_view task_id,
                                   std::int64_t duration_ms, const std::vector<CliLogDataEntry>& data) {
  if (!enabled_) return;
  ++seq_;
  const std::int64_t now = platform::clock_now_millis();
  JsonValue doc = JsonValue::object();
  doc.set("schema_version", JsonValue::integer(static_cast<std::int64_t>(1)));
  doc.set("kind", JsonValue::string("cli.operation"));
  doc.set("seq", JsonValue::integer(static_cast<std::int64_t>(seq_)));
  doc.set("ts_ms", JsonValue::integer(now));
  doc.set("ts", JsonValue::string(platform::clock_format_iso_millis(now)));
  doc.set("run_id", JsonValue::string(run_id_));
  doc.set("side", JsonValue::string("cli"));
  doc.set("severity", JsonValue::string(sanitize_log_text(severity, 32)));
  doc.set("type", JsonValue::string(sanitize_log_text(type, 64)));
  doc.set("message", JsonValue::string(sanitize_log_text(message)));
  if (!request_id.empty()) doc.set("request_id", JsonValue::string(sanitize_log_text(request_id, 128)));
  if (!task_id.empty()) doc.set("task_id", JsonValue::string(sanitize_log_text(task_id, 128)));
  if (duration_ms > 0) doc.set("duration_ms", JsonValue::integer(duration_ms));
  JsonValue data_value = JsonValue::object();
  for (const auto& entry : data) {
    data_value.set(sanitize_log_text(entry.key, 64), JsonValue::string(redact_value(entry.key, entry.value)));
  }
  doc.set("data", std::move(data_value));
  std::string text = doc.dump_compact();
  text.push_back('\n');
  std::string existing;
  std::string error;
  if (platform::fs_read_file(events_path_, existing, error)) {
    const std::size_t budget =
        kMaxEventsBytes > text.size() ? kMaxEventsBytes - text.size() : 0;
    if (existing.size() > budget) {
      const std::size_t cut = existing.rfind('\n', budget);
      existing = cut == std::string::npos ? std::string() : existing.substr(cut + 1);
    }
    text = existing + text;
  }
  write_atomically(events_path_, text);
  write_latest();
}

void CliOperationLog::write_meta(int exit_code, bool complete) {
  if (!enabled_) return;
  JsonValue doc = JsonValue::object();
  doc.set("schema_version", JsonValue::integer(static_cast<std::int64_t>(1)));
  doc.set("run_id", JsonValue::string(run_id_));
  doc.set("cli_run_id", JsonValue::string(run_id_));
  doc.set("project_root", JsonValue::string(project_root_));
  doc.set("side", JsonValue::string("cli"));
  doc.set("started_ms", JsonValue::integer(started_ms_));
  doc.set("ended", JsonValue::boolean(complete));
  doc.set("exit_code", JsonValue::integer(static_cast<std::int64_t>(exit_code)));
  doc.set("complete", JsonValue::boolean(complete));
  write_atomically(meta_path_, doc.dump_compact());
  write_latest();
}

void CliOperationLog::write_latest() {
  if (!enabled_) return;
  JsonValue doc = JsonValue::object();
  doc.set("run_id", JsonValue::string(run_id_));
  doc.set("project_root", JsonValue::string(project_root_));
  doc.set("ended", JsonValue::boolean(ended_));
  doc.set("exit_code", JsonValue::integer(static_cast<std::int64_t>(exit_code_)));
  write_atomically(latest_path_, doc.dump_compact());
}

}  // namespace journal
}  // namespace services
}  // namespace cli
}  // namespace gda
