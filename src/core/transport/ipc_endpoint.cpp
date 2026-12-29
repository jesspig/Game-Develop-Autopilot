#include "core/transport/ipc_endpoint.hpp"

#include <stdexcept>

#include "core/storage/project_store.hpp"
#include "core/transport/api_token.hpp"

namespace game_develop_autopilot {
namespace ipc_endpoint {

namespace {

std::string join_path(const std::string &dir, const std::string &name) {
  if (dir.empty()) {
    return name;
  }
  const char last = dir.back();
  if (last == '/' || last == '\\') {
    return dir + name;
  }
#ifdef _WIN32
  return dir + "\\" + name;
#else
  return dir + "/" + name;
#endif
}

std::string hash_key(const std::string &project_path) {
  return ProjectStore::project_path_hash(project_path);
}

std::string suffix_text(const std::string &random_suffix) {
  std::string text;
  for (const char ch : random_suffix) {
    if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
        (ch >= 'A' && ch <= 'F')) {
      text.push_back(ch);
      if (text.size() == kSocketSuffixChars) {
        break;
      }
    }
  }
  if (text.empty()) {
    throw std::invalid_argument("IPC socket suffix contains no hex characters");
  }
  return text;
}

std::string socket_file_name(const std::string &project_name,
                             const std::string &project_path, int pid,
                             const std::string &random_suffix,
                             bool include_project) {
  const std::string sanitized = ProjectStore::sanitize_project_name(project_name);
  const std::string base = sanitized.empty() ? std::string("project") : sanitized;
  const std::string identity =
      std::to_string(pid) + "-" + suffix_text(random_suffix);
  if (include_project) {
    return base + "-" + hash_key(project_path) + "-" + identity + ".sock";
  }
  return hash_key(project_path) + "-" + identity + ".sock";
}

} // namespace

std::string generate_socket_suffix() {
  static const char kHex[] = "0123456789abcdef";
  uint8_t bytes[kSocketSuffixChars];
  if (!game_develop_autopilot::api_token::random_bytes(bytes, sizeof(bytes))) {
    throw std::runtime_error("IPC socket suffix entropy source unavailable");
  }
  std::string suffix;
  suffix.reserve(kSocketSuffixChars);
  for (std::size_t i = 0; i < kSocketSuffixChars; ++i) {
    suffix.push_back(kHex[bytes[i] & 0x0Fu]);
  }
  return suffix;
}

std::string derive_socket_path(const std::string &project_name,
                               const std::string &project_path,
                               const std::string &run_dir,
                               const std::string &fallback_dir, int pid,
                               const std::string &random_suffix) {
  const std::string candidate = join_path(
      run_dir,
      socket_file_name(project_name, project_path, pid, random_suffix, true));
  if (candidate.size() <= kMaxSocketPathChars) {
    return candidate;
  }
  const std::string fallback_name =
      socket_file_name(project_name, project_path, pid, random_suffix, false);
  const std::string fallback = join_path(fallback_dir, fallback_name);
  if (fallback.size() <= kMaxSocketPathChars) {
    return fallback;
  }
  const std::size_t dir_budget = kMaxSocketPathChars - fallback_name.size() - 1;
  std::string trimmed_dir = fallback_dir.substr(
      0, fallback_dir.size() < dir_budget ? fallback_dir.size() : dir_budget);
  while (!trimmed_dir.empty() &&
         (trimmed_dir.back() == '/' || trimmed_dir.back() == '\\')) {
    trimmed_dir.pop_back();
  }
  return join_path(trimmed_dir, fallback_name);
}

} // namespace ipc_endpoint
} // namespace game_develop_autopilot