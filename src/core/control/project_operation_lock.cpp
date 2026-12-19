#include "core/control/project_operation_lock.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "core/path_util.hpp"

namespace gda {
namespace control {

namespace {

constexpr const char *kRedacted = "[redacted]";

} // namespace

std::string ProjectLockOwner::describe() const {
  std::string out = "request_id=" + request_id + " task_id=" + task_id;
  out += " connection_id=" + std::to_string(connection_id);
  out += " client_run_id=" + (client_run_id.empty() ? kRedacted : client_run_id);
  out += " client_project=" + (client_project.empty() ? kRedacted : client_project);
  out += " pid=" + std::to_string(pid);
  return out;
}

std::string ProjectOperationLock::normalize(const std::string &project_path) {
  if (project_path.empty()) return std::string();
  return game_develop_autopilot::normalize_path_separators(
      game_develop_autopilot::trim_path_trailing_separators(project_path));
}

ProjectLockResult ProjectOperationLock::acquire(const std::string &project_path,
                                                const ProjectLockOwner &owner,
                                                std::int64_t now_ms,
                                                std::int64_t deadline_ms) {
  ProjectLockResult result;
  const std::string key = normalize(project_path);
  if (key.empty()) {
    result.message = "project path is empty";
    return result;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  State &state = states_[key];
  if (!state.held) {
    state.held = true;
    state.owner = owner;
    state.owner.acquired_at_ms = now_ms;
    result.status = ProjectLockStatus::kAcquired;
    result.holder = state.owner;
    return result;
  }
  if (state.owner.task_id == owner.task_id && !owner.task_id.empty()) {
    result.status = ProjectLockStatus::kAcquired;
    result.holder = state.owner;
    return result;
  }
  result.holder = state.owner;
  if (deadline_ms > 0 && now_ms >= deadline_ms) {
    result.status = ProjectLockStatus::kStale;
    result.message = "project operation lock deadline exceeded";
    return result;
  }
  if (state.queue.size() >= kMaxWaiters) {
    result.message = "project operation lock wait queue is full";
    return result;
  }
  ProjectLockWaiter waiter;
  waiter.request_id = owner.request_id;
  waiter.task_id = owner.task_id;
  waiter.connection_id = owner.connection_id;
  waiter.deadline_ms = deadline_ms;
  waiter.enqueued_at_ms = now_ms;
  state.queue.push_back(waiter);
  result.status = ProjectLockStatus::kQueued;
  result.waiter = waiter;
  result.message = "project operation is busy; request queued";
  return result;
}

bool ProjectOperationLock::release(const std::string &project_path,
                                   const std::string &task_id) {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  if (found == states_.end() || !found->second.held) return false;
  State &state = found->second;
  if (state.owner.task_id != task_id) return false;
  state.held = false;
  state.owner = ProjectLockOwner();
  if (!state.queue.empty()) {
    const ProjectLockWaiter next = state.queue.front();
    state.queue.erase(state.queue.begin());
    state.held = true;
    state.owner.request_id = next.request_id;
    state.owner.task_id = next.task_id;
    state.owner.connection_id = next.connection_id;
    state.owner.acquired_at_ms = 0;
  }
  if (!state.held && state.queue.empty()) states_.erase(found);
  return true;
}

bool ProjectOperationLock::cancel_waiter(const std::string &project_path,
                                         const std::string &task_id) {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  if (found == states_.end()) return false;
  State &state = found->second;
  const auto before = state.queue.size();
  state.queue.erase(
      std::remove_if(state.queue.begin(), state.queue.end(),
                     [&task_id](const ProjectLockWaiter &waiter) {
                       return waiter.task_id == task_id;
                     }),
      state.queue.end());
  return state.queue.size() != before;
}

std::size_t ProjectOperationLock::close_connection(std::uint64_t connection_id) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::size_t removed = 0;
  for (auto it = states_.begin(); it != states_.end();) {
    State &state = it->second;
    const auto before = state.queue.size();
    state.queue.erase(
        std::remove_if(state.queue.begin(), state.queue.end(),
                       [connection_id](const ProjectLockWaiter &waiter) {
                         return waiter.connection_id == connection_id;
                       }),
        state.queue.end());
    removed += before - state.queue.size();
    if (!state.held && state.queue.empty()) it = states_.erase(it);
    else ++it;
  }
  return removed;
}

std::vector<std::string> ProjectOperationLock::poll(std::int64_t now_ms) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> promoted;
  for (auto it = states_.begin(); it != states_.end();) {
    State &state = it->second;
    for (auto waiter = state.queue.begin(); waiter != state.queue.end();) {
      if (waiter->deadline_ms > 0 && now_ms >= waiter->deadline_ms) {
        waiter = state.queue.erase(waiter);
        continue;
      }
      ++waiter;
    }
    if (!state.held && !state.queue.empty()) {
      const ProjectLockWaiter next = state.queue.front();
      state.queue.erase(state.queue.begin());
      state.held = true;
      state.owner.request_id = next.request_id;
      state.owner.task_id = next.task_id;
      state.owner.connection_id = next.connection_id;
      state.owner.acquired_at_ms = now_ms;
      promoted.push_back(next.task_id);
    }
    if (!state.held && state.queue.empty()) it = states_.erase(it);
    else ++it;
  }
  return promoted;
}

bool ProjectOperationLock::is_held(const std::string &project_path) const {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  return found != states_.end() && found->second.held;
}

ProjectLockOwner ProjectOperationLock::holder(const std::string &project_path) const {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  return found == states_.end() ? ProjectLockOwner() : found->second.owner;
}

std::vector<ProjectLockWaiter> ProjectOperationLock::waiters(
    const std::string &project_path) const {
  const std::string key = normalize(project_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = states_.find(key);
  return found == states_.end() ? std::vector<ProjectLockWaiter>()
                                : found->second.queue;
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