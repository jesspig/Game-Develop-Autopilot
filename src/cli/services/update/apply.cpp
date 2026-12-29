#include "services/update/apply.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include <version.hpp>

#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/crypto/sha256.hpp"

namespace gda {
namespace cli {
namespace services {
namespace update {
namespace {

using gda::cli::model::JsonValue;

std::string iso_now() { return gda::cli::platform::clock_format_iso_millis(gda::cli::platform::clock_now_millis()); }

std::string normalize_key(std::string_view path) {
  return gda::cli::platform::path_key(gda::cli::platform::path_absolute(path));
}

JsonValue result_document(bool ok, bool rolled_back, const std::string& reason, const std::string& error,
                          const std::string& expected) {
  JsonValue document = JsonValue::object();
  document.set("schema_version", JsonValue::number(1));
  document.set("started_at", JsonValue::string(iso_now()));
  document.set("finished_at", JsonValue::string(iso_now()));
  JsonValue targets = JsonValue::array();
  targets.push(JsonValue::string("cli"));
  document.set("targets", std::move(targets));
  JsonValue results = JsonValue::array();
  JsonValue item = JsonValue::object();
  item.set("artifact", JsonValue::string("cli"));
  item.set("from", JsonValue::string(GDA_VERSION));
  item.set("to", JsonValue::string(expected));
  item.set("source", JsonValue::string("cache"));
  item.set("ok", JsonValue::boolean(ok));
  item.set("action", JsonValue::string(ok ? "updated" : (rolled_back ? "rolled_back" : "failed")));
  item.set("error", JsonValue::string(error));
  results.push(std::move(item));
  document.set("results", std::move(results));
  JsonValue rollback = JsonValue::object();
  rollback.set("performed", JsonValue::boolean(rolled_back));
  rollback.set("reason", JsonValue::string(reason));
  document.set("rollback", std::move(rollback));
  JsonValue restart = JsonValue::object();
  restart.set("exit_requested", JsonValue::boolean(false));
  restart.set("exit_code", JsonValue::number(0));
  document.set("cli_restart", std::move(restart));
  return document;
}

void write_result(const std::string& plugin_root, const JsonValue& document) {
  const std::string directory = gda::cli::platform::path_join(plugin_root, "cache");
  std::string error;
  if (!gda::cli::platform::fs_make_directories(directory, error)) return;
  const std::string target = update_result_path(plugin_root);
  const std::string temp = target + "." + std::to_string(gda::cli::platform::process_current_pid()) + ".tmp";
  std::string text = document.dump_pretty();
  text.push_back('\n');
  if (!gda::cli::platform::fs_write_file(temp, text, error)) return;
  gda::cli::platform::fs_replace_file(temp, target, error);
}

std::string strip_version_prefix(std::string value) {
  if (!value.empty() && value.front() == 'v') value.erase(value.begin());
  return value;
}

struct TempFileGuard {
  std::string path;
  ~TempFileGuard() {
    if (path.empty()) return;
    std::string ignored;
    gda::cli::platform::fs_remove_file(path, ignored);
  }
  void release() { path.clear(); }
};

std::string lower_ascii(std::string value) {
  for (char& ch : value) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  return value;
}

bool capture_version_output(const std::string& path, std::string& output, std::string& error) {
  const std::string directory = gda::cli::platform::path_parent(path);
  const std::string stamp = std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                            std::to_string(gda::cli::platform::clock_now_millis());
  const std::string log_path =
      gda::cli::platform::path_join(directory, ".gda-version-" + stamp + ".out");
  TempFileGuard log_guard{log_path};
  gda::cli::platform::ProcessLaunch launch;
  launch.executable = path;
  launch.arguments = {"--version"};
  launch.log_path = log_path;
  const gda::cli::platform::ProcessStart started = gda::cli::platform::process_launch(launch);
  if (!started.started) {
    error = started.error;
    return false;
  }
  int exit_code = -1;
  if (!gda::cli::platform::process_wait_for(started.pid, 30000, exit_code)) {
    const gda::cli::platform::Termination termination =
        gda::cli::platform::process_terminate(started.pid, false);
    gda::cli::platform::process_reap(started.pid);
    error = termination.outcome == gda::cli::platform::TerminationOutcome::Failed
                ? "timed out waiting for --version; failed to terminate: " + termination.detail
                : "timed out waiting for --version";
    return false;
  }
  if (exit_code != 0) {
    error = "updated binary --version exited with code " + std::to_string(exit_code);
    return false;
  }
  if (!gda::cli::platform::fs_read_file(log_path, output, error)) {
    return false;
  }
  return true;
}

bool verify_binary(const std::string& path, const std::string& expected, std::string& error) {
  std::string output;
  if (!capture_version_output(path, output, error)) {
    error = "updated binary failed --version: " + error;
    return false;
  }
  JsonValue document;
  std::string parse_error;
  if (!gda::cli::model::parse_json(output, document, parse_error)) {
    error = "updated binary --version output is not a JSON envelope: " + parse_error;
    return false;
  }
  const JsonValue* data = document.find("data");
  const JsonValue* version = data != nullptr ? data->find("version") : nullptr;
  if (version == nullptr || !version->is_string()) {
    error = "updated binary --version output has no data.version";
    return false;
  }
  const std::string reported = strip_version_prefix(version->as_string());
  if (reported != strip_version_prefix(expected)) {
    error = "updated binary reports '" + reported + "', expected " + expected;
    return false;
  }
  return true;
}
}  // namespace

bool wait_for_parent(std::int64_t parent_pid, int timeout_millis) {
  if (parent_pid <= 0) return true;
  const std::int64_t deadline = gda::cli::platform::clock_monotonic_millis() + timeout_millis;
  while (gda::cli::platform::process_is_alive(parent_pid)) {
    if (gda::cli::platform::clock_monotonic_millis() >= deadline) return false;
    gda::cli::platform::sleep_millis(50);
  }
  return true;
}

std::string update_result_path(const std::string& plugin_root) {
  return gda::cli::platform::path_join(gda::cli::platform::path_join(plugin_root, "cache"), "update-result.json");
}

bool parse_apply_flags(const std::vector<std::string>& args, ApplyFlags& out, std::string& error) {
  out = ApplyFlags();
  error.clear();
  for (std::size_t index = 0; index < args.size(); ++index) {
    const std::string& token = args[index];
    const auto value = [&args, &index, &token](const std::string& name, std::string& target) -> bool {
      if (token.rfind(name + "=", 0) == 0) {
        target = token.substr(name.size() + 1);
        return true;
      }
      if (token == name && index + 1 < args.size()) {
        target = args[index + 1];
        ++index;
        return true;
      }
      return false;
    };
    if (value("--source", out.source)) continue;
    if (value("--target", out.target)) continue;
    if (value("--expected-version", out.expected_version)) continue;
    if (value("--expected-sha256", out.expected_sha256)) continue;
    if (value("--log", out.log_path)) continue;
    std::string parent;
    if (value("--parent-pid", parent)) {
      if (parent.empty() || parent.find_first_not_of("0123456789") != std::string::npos) {
        error = "invalid --parent-pid: expected decimal digits";
        return false;
      }
      errno = 0;
      char* end = nullptr;
      const auto parsed = std::strtoll(parent.c_str(), &end, 10);
      if (errno == ERANGE || end == nullptr || *end != '\0' || parsed <= 0 ||
          parsed > gda::cli::platform::kMaxProcessId) {
        error = "invalid --parent-pid: out of range";
        return false;
      }
      out.parent_pid = parsed;
      continue;
    }
    if (token == "--skip-verify") {
      out.skip_verify = true;
      continue;
    }
    error = "unknown apply-update flag: " + token;
    return false;
  }
  return true;
}

bool artifact_is_live(std::string_view entry, std::string_view name, bool staged_new) {
  std::string_view digits;
  if (staged_new) {
    const std::size_t dash = entry.rfind('-');
    if (dash == std::string_view::npos) return false;
    digits = entry.substr(dash + 1);
  } else {
    const std::string marker = std::string(name) + ".old-";
    const std::size_t pos = entry.find(marker);
    if (pos == std::string_view::npos) return false;
    digits = entry.substr(pos + marker.size());
    const std::size_t dash = digits.find('-');
    if (dash != std::string_view::npos) digits = digits.substr(0, dash);
  }
  if (digits.empty() || digits.find_first_not_of("0123456789") != std::string_view::npos) return false;
  errno = 0;
  char* end = nullptr;
  const auto pid = std::strtoll(std::string(digits).c_str(), &end, 10);
  if (errno == ERANGE || end == nullptr || *end != '\0' ||
      !gda::cli::platform::valid_process_id(pid)) {
    return false;
  }
  return gda::cli::platform::process_is_alive(pid);
}

int cleanup_stale_update_artifacts(const std::string& target, std::vector<std::string>& removed) {
  removed.clear();
  const std::string directory = gda::cli::platform::path_parent(target);
  const std::string name = gda::cli::platform::path_filename(target);
  std::vector<std::string> entries;
  std::string error;
  if (!gda::cli::platform::fs_list_directory(directory, entries, error)) return 0;
  for (const std::string& entry : entries) {
    const bool stale_new = entry.rfind("." + name + "-new-", 0) == 0 || entry.rfind(".gda-new-", 0) == 0;
    const bool stale_old = entry.rfind(name + ".old-", 0) == 0;
    if (!stale_new && !stale_old) continue;
    const std::string path = gda::cli::platform::path_join(directory, entry);
    if (stale_new) {
      if (artifact_is_live(entry, name, true)) continue;
      std::string remove_error;
      if (gda::cli::platform::fs_remove_file(path, remove_error)) removed.push_back(entry);
      continue;
    }
    const std::string suffix = entry.substr(name.size() + 5);
    bool digits = !suffix.empty();
    for (const char ch : suffix) {
      if (ch < '0' || ch > '9') digits = false;
    }
    if (!digits || artifact_is_live(entry, name, false)) continue;
    std::string remove_error;
    if (gda::cli::platform::fs_remove_file(path, remove_error)) removed.push_back(entry);
  }
  return static_cast<int>(removed.size());
}

int cleanup_stale_new_files(const std::string& target) {
  const std::string directory = gda::cli::platform::path_parent(target);
  const std::string name = gda::cli::platform::path_filename(target);
  std::vector<std::string> entries;
  std::string error;
  if (!gda::cli::platform::fs_list_directory(directory, entries, error)) return 0;
  int removed = 0;
  for (const std::string& entry : entries) {
    if (entry.rfind("." + name + "-new-", 0) != 0) continue;
    if (artifact_is_live(entry, name, true)) continue;
    std::string remove_error;
    if (gda::cli::platform::fs_remove_file(gda::cli::platform::path_join(directory, entry), remove_error)) {
      ++removed;
    }
  }
  return removed;
}

int apply_update(const ApplyFlags& flags, const std::string& plugin_root,
                 const std::string& current_executable, std::int64_t parent_pid, int parent_wait_millis) {
  const std::int64_t effective_parent = parent_pid > 0 ? parent_pid : flags.parent_pid;
  if (flags.source.empty() || flags.target.empty() || flags.expected_version.empty() ||
      flags.expected_sha256.empty()) {
    write_result(plugin_root,
                 result_document(false, false, "", "apply-update requires --source, --target, --expected-version, and "
                                                   "--expected-sha256",
                                 flags.expected_version));
    return 2;
  }
  if (flags.skip_verify) {
    write_result(plugin_root, result_document(false, false, "",
                                              "--skip-verify is not allowed; the updated binary must be verified",
                                              flags.expected_version));
    return 2;
  }
  if (normalize_key(flags.target) != normalize_key(current_executable)) {
    write_result(plugin_root, result_document(false, false, "",
                                              "--target must be the currently running gda executable",
                                              flags.expected_version));
    return 2;
  }
  if (effective_parent > 0 &&
      effective_parent != gda::cli::platform::process_parent_pid()) {
    write_result(plugin_root, result_document(false, false,
                                              "", "--parent-pid does not match the parent process of apply-update",
                                              flags.expected_version));
    return 2;
  }
  if (!wait_for_parent(effective_parent, parent_wait_millis)) {
    write_result(plugin_root, result_document(false, false, "", "parent process did not exit before timeout",
                                               flags.expected_version));
    return 1;
  }

  const std::string directory = gda::cli::platform::path_parent(flags.target);
  const std::string temp = gda::cli::platform::path_join(
      directory, "." + gda::cli::platform::path_filename(flags.target) + "-new-" +
                     std::to_string(gda::cli::platform::process_current_pid()));
  const std::string backup = flags.target + ".old-" +
                             std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                             std::to_string(gda::cli::platform::clock_now_millis());
  TempFileGuard staged_guard{temp};
  std::string error;
  std::string bytes;
  if (!gda::cli::platform::fs_make_directories(directory, error) ||
      !gda::cli::platform::fs_read_file(flags.source, bytes, error)) {
    write_result(plugin_root, result_document(false, false, "", error, flags.expected_version));
    return 1;
  }
  {
    const std::string actual_sha = lower_ascii(gda::cli::services::crypto::sha256_hex(bytes));
    const std::string expected_sha = lower_ascii(flags.expected_sha256);
    const bool well_formed = expected_sha.size() == 64 &&
        expected_sha.find_first_not_of("0123456789abcdef") == std::string::npos;
    if (!well_formed || actual_sha != expected_sha) {
      write_result(plugin_root, result_document(false, false, "",
                                               "source sha256 does not match --expected-sha256",
                                               flags.expected_version));
      return 2;
    }
  }
  if (!gda::cli::platform::fs_write_file(temp, bytes, error) ||
      !gda::cli::platform::fs_make_executable(temp, error)) {
    write_result(plugin_root, result_document(false, false, "", error, flags.expected_version));
    return 1;
  }
  const bool had_target = gda::cli::platform::fs_exists(flags.target);
  if (had_target && !gda::cli::platform::fs_replace_file_with_backup(temp, flags.target, backup, error)) {
    write_result(plugin_root, result_document(false, false, "", error, flags.expected_version));
    return 1;
  }
  if (!had_target && !gda::cli::platform::fs_rename(temp, flags.target, error)) {
    write_result(plugin_root, result_document(false, false, "", error, flags.expected_version));
    return 1;
  }
  staged_guard.release();
  std::string verify_error;
  if (!verify_binary(flags.target, flags.expected_version, verify_error)) {
    bool restored = false;
    std::string recovery_error;
    if (had_target) {
      restored = gda::cli::platform::fs_replace_file(backup, flags.target, recovery_error);
      if (!restored) verify_error += "; restore failed: " + recovery_error;
    } else if (!gda::cli::platform::fs_remove_file(flags.target, recovery_error)) {
      verify_error += "; failed to remove unverified binary: " + recovery_error;
    }
    write_result(plugin_root, result_document(false, restored, verify_error, verify_error, flags.expected_version));
    return 1;
  }
  std::string remove_error;
  gda::cli::platform::fs_remove_file(backup, remove_error);
  write_result(plugin_root, result_document(true, false, "", "", flags.expected_version));
  if (!flags.log_path.empty()) {
    std::string existing;
    std::string read_error;
    gda::cli::platform::fs_read_file(flags.log_path, existing, read_error);
    existing += "updated " + flags.target + " to " + flags.expected_version + "\n";
    std::string write_error;
    gda::cli::platform::fs_write_file(flags.log_path, existing, write_error);
  }
  return 0;
}

}  // namespace update
}  // namespace services
}  // namespace cli
}  // namespace gda
