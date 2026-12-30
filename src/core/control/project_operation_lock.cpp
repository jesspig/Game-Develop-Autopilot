#include "core/control/project_operation_lock.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <mutex>
#include <string>

#include "core/path_util.hpp"

namespace gda {
namespace control {

namespace {

constexpr std::size_t kMaxFieldChars = 128;

std::string sanitize_field(const std::string &value) {
  static const char kHex[] = "0123456789abcdef";
  std::string out;
  const std::size_t size = std::min(value.size(), kMaxFieldChars);
  for (std::size_t i = 0; i < size; ++i) {
    const unsigned char c = static_cast<unsigned char>(value[i]);
    if (c < 0x20 || c == 0x7F || c == ' ' || c == '=' || c == '"') {
      out.push_back('%');
      out.push_back(kHex[(c >> 4) & 0x0Fu]);
      out.push_back(kHex[c & 0x0Fu]);
    } else {
      out.push_back(static_cast<char>(c));
    }
  }
  if (value.size() > kMaxFieldChars) {
    out += "...";
  }
  return out.empty() ? std::string("<empty>") : out;
}

} // namespace

std::string ProjectLockOwner::describe() const {
  std::string out = "request_id=" + sanitize_field(request_id) +
                    " task_id=" + sanitize_field(task_id);
  out += " connection_id=" + std::to_string(connection_id);
  out += " client_run_id=" + sanitize_field(client_run_id);
  out += " client_project=" + sanitize_field(client_project);
  out += " pid=" + std::to_string(pid);
  out += " acquired_at_ms=" + std::to_string(acquired_at_ms);
  return out;
}

std::string ProjectOperationLock::normalize(const std::string &project_path) {
  if (project_path.empty()) return std::string();
  std::string key = game_develop_autopilot::normalize_path_separators(
      game_develop_autopilot::trim_path_trailing_separators(project_path));
#ifdef _WIN32
  for (char &ch : key) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
#endif
  return key;
}

ProjectLockResult ProjectOperationLock::acquire(const std::string &project_path,
                                                const ProjectLockOwner &owner,
                                                std::int64_t now_ms) {
  ProjectLockResult result;
  const std::string key = normalize(project_path);
  if (key.empty()) {
    result.message = "project path is empty";
    return result;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  State &state = states_[key];
  const bool same_owner =
      (!owner.request_id.empty() && state.owner.request_id == owner.request_id) ||
      (owner.request_id.empty() && state.owner.request_id.empty() &&
       !owner.task_id.empty() && state.owner.task_id == owner.task_id);
  if (same_owner) {
    result.status = ProjectLockStatus::kAcquired;
    result.holder = state.owner;
    return result;
  }
  if (state.owner.request_id.empty() && state.owner.task_id.empty()) {
    state.owner = owner;
    state.owner.acquired_at_ms = now_ms;
    result.status = ProjectLockStatus::kAcquired;
    result.holder = state.owner;
    return result;
  }
  result.holder = state.owner;
  result.message = "project operation is busy; holder " + state.owner.describe();
  return result;
}

bool ProjectOperationLock::bind_task(const std::string &project_path,
                                     const std::string &request_id,
                                     const std::string &task_id) {
  const std::string key = normalize(project_path);
  if (key.empty() || request_id.empty() || task_id.empty()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  if (found == states_.end() || found->second.owner.request_id != request_id) {
    return false;
  }
  found->second.owner.task_id = task_id;
  return true;
}

bool ProjectOperationLock::release(const std::string &project_path,
                                   const std::string &key) {
  const std::string normalized = normalize(project_path);
  if (normalized.empty() || key.empty()) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(normalized);
  if (found == states_.end()) return false;
  const ProjectLockOwner &owner = found->second.owner;
  if (owner.request_id != key && (owner.task_id.empty() || owner.task_id != key)) {
    return false;
  }
  states_.erase(found);
  return true;
}

bool ProjectOperationLock::is_held(const std::string &project_path) const {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  return found != states_.end();
}

ProjectLockOwner ProjectOperationLock::holder(const std::string &project_path) const {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  return found == states_.end() ? ProjectLockOwner() : found->second.owner;
}

std::size_t ProjectOperationLock::size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return states_.size();
}

void ProjectOperationLock::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  states_.clear();
}

} // namespace control
} // namespace gda
