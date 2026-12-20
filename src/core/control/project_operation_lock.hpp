#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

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

enum class ProjectLockStatus { kAcquired, kBusy };

struct ProjectLockResult {
  ProjectLockStatus status = ProjectLockStatus::kBusy;
  ProjectLockOwner holder;
  std::string message;
};

class ProjectOperationLock {
 public:
  static std::string normalize(const std::string &project_path);

  ProjectLockResult acquire(const std::string &project_path,
                            const ProjectLockOwner &owner,
                            std::int64_t now_ms);
  bool bind_task(const std::string &project_path,
                 const std::string &request_id, const std::string &task_id);
  bool release(const std::string &project_path, const std::string &key);
  bool is_held(const std::string &project_path) const;
  ProjectLockOwner holder(const std::string &project_path) const;
  std::size_t size() const;
  void clear();

 private:
  struct State {
    ProjectLockOwner owner;
  };
  mutable std::mutex mutex_;
  std::map<std::string, State> states_;
};

} // namespace control
} // namespace gda
