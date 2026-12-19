#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace gda {
namespace control {

struct ProjectLockOwner {
  std::string request_id;
  std::string task_id;
  std::uint64_t connection_id = 0;
  std::string client_run_id;
  std::string client_project;
  int pid = 0;
  std::int64_t acquired_at_ms = 0;
  std::string describe() const;
};

struct ProjectLockWaiter {
  std::string request_id;
  std::string task_id;
  std::uint64_t connection_id = 0;
  std::int64_t deadline_ms = 0;
  std::int64_t enqueued_at_ms = 0;
};

enum class ProjectLockStatus { kAcquired, kQueued, kBusy, kStale };

struct ProjectLockResult {
  ProjectLockStatus status = ProjectLockStatus::kBusy;
  ProjectLockOwner holder;
  ProjectLockWaiter waiter;
  std::string message;
};

class ProjectOperationLock {
 public:
  static constexpr std::size_t kMaxWaiters = 64;
  static std::string normalize(const std::string &project_path);

  ProjectLockResult acquire(const std::string &project_path,
                            const ProjectLockOwner &owner,
                            std::int64_t now_ms,
                            std::int64_t deadline_ms);
  bool release(const std::string &project_path, const std::string &task_id);
  bool cancel_waiter(const std::string &project_path, const std::string &task_id);
  std::size_t close_connection(std::uint64_t connection_id);
  std::vector<std::string> poll(std::int64_t now_ms);
  bool is_held(const std::string &project_path) const;
  ProjectLockOwner holder(const std::string &project_path) const;
  std::vector<ProjectLockWaiter> waiters(const std::string &project_path) const;
  std::size_t size() const;
  void clear();

 private:
  struct State {
    bool held = false;
    ProjectLockOwner owner;
    std::vector<ProjectLockWaiter> queue;
  };
  mutable std::mutex mutex_;
  std::map<std::string, State> states_;
};

} // namespace control
} // namespace gda