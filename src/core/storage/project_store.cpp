#include "core/storage/project_store.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "core/config.hpp"
#include "core/storage/gda_home.hpp"
#include "core/path_util.hpp"
#include "core/observability/trace_recorder.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot {

namespace {

constexpr const char *kStoreProjectsDirName = "projects";
constexpr const char *kStoreInstancesDirName = "instances";
constexpr const char *kStoreGlobalConfigFileName = "config.json";
constexpr std::size_t kStoreProjectNameMaxLength = 40;
constexpr char kInstallRootDirName[] = ".gda";
constexpr char kInstallMarkerName[] = "install.json";

std::vector<std::string> json_paths_in_dir(const std::string &dir) {
  std::vector<std::string> paths;
  std::error_code ec;
  std::filesystem::directory_iterator entries(to_fs_path(dir), ec);
  if (ec) {
    return paths;
  }
  for (const auto &entry : entries) {
    std::error_code entry_ec;
    if (!entry.is_regular_file(entry_ec) || entry_ec) {
      continue;
    }
    const std::string path = entry.path().u8string();
    if (path.size() >= 5 && path.compare(path.size() - 5, 5, ".json") == 0) {
      paths.push_back(path);
    }
  }
  return paths;
}

} // namespace

std::string ProjectStore::sanitize_project_name(const std::string &project_name) {
  std::string sanitized = sanitize_path_component(project_name);
  if (sanitized.size() > kStoreProjectNameMaxLength) {
    sanitized.resize(kStoreProjectNameMaxLength);
  }
  return sanitized;
}

std::string ProjectStore::project_path_hash(const std::string &project_path) {
  const std::string normalized = normalize_path_separators(project_path);
  const std::string digest = TraceRecorder::fnv1a_hex(normalized);
  if (digest.size() <= static_cast<std::size_t>(GDA_PROJECT_HASH_LENGTH)) {
    return digest;
  }
  return digest.substr(0, static_cast<std::size_t>(GDA_PROJECT_HASH_LENGTH));
}

std::string ProjectStore::project_dir_name(const std::string &project_name,
                                           const std::string &project_path) {
  std::string prefix_source = path_basename(project_path);
  if (prefix_source.empty()) {
    prefix_source = project_name;
  }
  return sanitize_project_name(prefix_source) + "-" +
         project_path_hash(project_path);
}

std::string ProjectStore::root_dir() {
  const std::string home = HomeResolver::gda_home();
  if (home.empty()) {
    return std::string();
  }
  return join_path(home, GDA_HOME_DIR_NAME);
}

InstallScopeState ProjectStore::install_state(const std::string &project_path) {
  if (project_path.empty()) {
    return InstallScopeState::kGlobal;
  }
  const std::filesystem::path marker =
      to_fs_path(join_path(join_path(normalize_path_separators(project_path),
                                    kInstallRootDirName),
                           kInstallMarkerName));
  std::error_code ec;
  if (!std::filesystem::exists(marker, ec) || ec) {
    return ec ? InstallScopeState::kInvalid : InstallScopeState::kGlobal;
  }
  std::ifstream input(marker, std::ios::binary);
  if (!input) {
    return InstallScopeState::kInvalid;
  }
  std::string text((std::istreambuf_iterator<char>(input)),
                   std::istreambuf_iterator<char>());
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
      static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
    text.erase(0, 3);
  }
  try {
    const util::JsonValue doc = util::JsonValue::Parse(text);
    if (!doc.IsObject()) {
      return InstallScopeState::kInvalid;
    }
    const auto &object = doc.GetObject();
    const auto schema = object.find("schema_version");
    const auto scope = object.find("scope");
    if (schema == object.end() || !schema->second.IsInt() ||
        schema->second.GetInt() != 1 || scope == object.end() ||
        !scope->second.IsString() || scope->second.GetString() != "project") {
      return InstallScopeState::kInvalid;
    }
    return InstallScopeState::kProject;
  } catch (...) {
    return InstallScopeState::kInvalid;
  }
}

std::string ProjectStore::root_dir_for_project(const std::string &project_path) {
  const InstallScopeState state = install_state(project_path);
  if (state == InstallScopeState::kInvalid) {
    return std::string();
  }
  if (state == InstallScopeState::kProject) {
    return join_path(normalize_path_separators(project_path), kInstallRootDirName);
  }
  return root_dir();
}

std::string ProjectStore::project_dir_for_path(const std::string &project_path) {
  const InstallScopeState state = install_state(project_path);
  if (state == InstallScopeState::kInvalid) {
    return std::string();
  }
  if (state == InstallScopeState::kProject) {
    return join_path(normalize_path_separators(project_path), kInstallRootDirName);
  }
  const std::string root = root_dir();
  if (root.empty()) {
    return std::string();
  }
  return join_path(join_path(root, kStoreProjectsDirName),
                   project_dir_name(std::string(), project_path));
}

std::string ProjectStore::project_dir(const std::string &project_name,
                                      const std::string &project_path) {
  if (install_state(project_path) == InstallScopeState::kInvalid) {
    return std::string();
  }
  if (install_state(project_path) == InstallScopeState::kProject) {
    return root_dir_for_project(project_path);
  }
  const std::string root = root_dir();
  if (root.empty()) {
    return std::string();
  }
  return join_path(join_path(root, kStoreProjectsDirName),
                   project_dir_name(project_name, project_path));
}

std::string ProjectStore::global_config_path() {
  const std::string root = root_dir();
  if (root.empty()) {
    return std::string();
  }
  return join_path(root, kStoreGlobalConfigFileName);
}

std::string ProjectStore::project_config_path(const std::string &project_path) {
  const std::string project = project_dir_for_path(project_path);
  if (project.empty()) {
    return std::string();
  }
  return join_path(project, kStoreGlobalConfigFileName);
}

std::vector<std::string> ProjectStore::instance_file_paths(const std::string &project_path) {
  if (!project_path.empty()) {
    const InstallScopeState state = install_state(project_path);
    if (state == InstallScopeState::kInvalid) {
      return {};
    }
    if (state == InstallScopeState::kProject) {
      return json_paths_in_dir(join_path(root_dir_for_project(project_path), kStoreInstancesDirName));
    }
  }
  std::vector<std::string> paths;
  const std::string projects_dir = join_path(root_dir(), kStoreProjectsDirName);
  std::error_code ec;
  std::filesystem::directory_iterator projects(to_fs_path(projects_dir), ec);
  if (ec) {
    return paths;
  }
  for (const std::filesystem::directory_entry &project : projects) {
    std::error_code project_ec;
    if (!project.is_directory(project_ec) || project_ec) {
      continue;
    }
    const std::vector<std::string> found = json_paths_in_dir(
        join_path(normalize_path_separators(project.path().u8string()),
                  kStoreInstancesDirName));
    paths.insert(paths.end(), found.begin(), found.end());
  }
  return paths;
}

std::string ProjectStore::instance_dir(const std::string &project_path) {
  const std::string project = project_dir_for_path(project_path);
  if (project.empty()) {
    return std::string();
  }
  return join_path(project, kStoreInstancesDirName);
}

} // namespace game_develop_autopilot