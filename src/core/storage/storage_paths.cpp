#include "core/storage/storage_paths.hpp"

#include <string>

#include "core/path_util.hpp"
#include "core/storage/project_store.hpp"

namespace game_develop_autopilot {

namespace {

constexpr const char *kLogsDirName = "logs";
constexpr const char *kCapturesDirName = "captures";
std::string normalized_project_path(const std::string &project_path) {
  return trim_path_trailing_separators(project_path);
}

std::string project_sub_dir(const std::string &project_path,
                             const char *name) {
  const std::string dir = StoragePaths::project_dir(project_path);
  if (dir.empty()) {
    return std::string();
  }
  return join_path(dir, name);
}

} // namespace

std::string StoragePaths::project_dir(const std::string &project_path) {
  const std::string normalized = normalized_project_path(project_path);
  if (normalized.empty()) {
    return std::string();
  }
  return ProjectStore::project_dir(std::string(), normalized);
}

std::string StoragePaths::project_config_path(const std::string &project_path) {
  const std::string normalized = normalized_project_path(project_path);
  if (normalized.empty()) {
    return std::string();
  }
  return ProjectStore::project_config_path(normalized);
}

std::string StoragePaths::log_dir(const std::string &project_path) {
  return project_sub_dir(project_path, kLogsDirName);
}

std::string StoragePaths::captures_dir(const std::string &project_path) {
  return project_sub_dir(project_path, kCapturesDirName);
}

} // namespace game_develop_autopilot
