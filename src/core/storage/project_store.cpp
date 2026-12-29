#include "core/storage/project_store.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "core/config.hpp"
#include "core/path_util.hpp"
#include "util/json_value.hpp"
#include "util/hash_util.hpp"

namespace game_develop_autopilot {

namespace {

constexpr const char *kStoreInstancesDirName = "instances";
constexpr const char *kStoreProjectConfigFileName = "config.json";
constexpr std::size_t kStoreProjectNameMaxLength = 40;
constexpr std::uintmax_t kInstallMarkerMaxBytes = 4ULL * 1024ULL * 1024ULL;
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
    std::size_t lead = sanitized.size();
    while (lead > 0 &&
           (static_cast<unsigned char>(sanitized[lead - 1]) & 0xC0U) == 0x80U) {
      --lead;
    }
    if (lead > 0) {
      const unsigned char first =
          static_cast<unsigned char>(sanitized[lead - 1]);
      const std::size_t expected =
          first < 0x80U
              ? 1
              : (first & 0xE0U) == 0xC0U
                    ? 2
                    : (first & 0xF0U) == 0xE0U
                          ? 3
                          : (first & 0xF8U) == 0xF0U ? 4 : 1;
      if (sanitized.size() - (lead - 1) < expected) {
        sanitized.resize(lead - 1);
      }
    }
  }
  return sanitized;
}

std::string ProjectStore::project_path_hash(const std::string &project_path) {
  const std::string normalized = normalize_path_separators(project_path);
  const std::string digest = util::fnv1a64_hex(normalized);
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

InstallScopeState ProjectStore::install_state(const std::string &project_path) {
  if (project_path.empty()) {
    return InstallScopeState::kInvalid;
  }
  const std::filesystem::path marker =
      to_fs_path(join_path(join_path(normalize_path_separators(project_path),
                                    kInstallRootDirName),
                           kInstallMarkerName));
  std::error_code ec;
  if (!std::filesystem::exists(marker, ec) || ec) {
    return InstallScopeState::kInvalid;
  }
  const auto size = std::filesystem::file_size(marker, ec);
  if (ec || size > kInstallMarkerMaxBytes) {
    return InstallScopeState::kInvalid;
  }
  std::ifstream input(marker, std::ios::binary);
  if (!input) {
    return InstallScopeState::kInvalid;
  }
  std::string text(static_cast<std::size_t>(size), '\0');
  if (!text.empty()) {
    input.read(&text[0], static_cast<std::streamsize>(text.size()));
    if (static_cast<std::size_t>(input.gcount()) != text.size()) {
      return InstallScopeState::kInvalid;
    }
  }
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
  return join_path(normalize_path_separators(project_path), kInstallRootDirName);
}

std::string ProjectStore::project_dir_for_path(const std::string &project_path) {
  return root_dir_for_project(project_path);
}

std::string ProjectStore::project_dir(const std::string &project_name,
                                      const std::string &project_path) {
  (void)project_name;
  return root_dir_for_project(project_path);
}

std::string ProjectStore::project_config_path(const std::string &project_path) {
  const std::string project = project_dir_for_path(project_path);
  if (project.empty()) {
    return std::string();
  }
  return join_path(project, kStoreProjectConfigFileName);
}

std::vector<std::string> ProjectStore::instance_file_paths(const std::string &project_path) {
  const std::string root = root_dir_for_project(project_path);
  if (root.empty()) {
    return {};
  }
  return json_paths_in_dir(join_path(root, kStoreInstancesDirName));
}

std::string ProjectStore::instance_dir(const std::string &project_path) {
  const std::string project = project_dir_for_path(project_path);
  if (project.empty()) {
    return std::string();
  }
  return join_path(project, kStoreInstancesDirName);
}

} // namespace game_develop_autopilot
