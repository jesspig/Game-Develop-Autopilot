#ifndef GDA_PROJECT_PATH_HPP
#define GDA_PROJECT_PATH_HPP

#include <godot_cpp/classes/project_settings.hpp>
#include "error_util.hpp"
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <cstring>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <winioctl.h>
#undef GetObject
#endif

namespace game_develop_autopilot {
namespace util {

struct ProjectPath {
  std::string value;
  std::string error;

  bool valid() const { return error.empty(); }
};

inline std::string project_path_slashes(std::string path) {
  for (char &c : path) {
    if (c == '\\')
      c = '/';
  }
  return path;
}

inline std::string project_path_root_prefix(std::string path) {
  path = project_path_slashes(std::move(path));
  if (path.size() == 3 && path[1] == ':' && path[2] == '/') {
    return path;
  }
  while (path.size() > 1 && path.back() == '/') {
    path.pop_back();
  }
  return path;
}

inline std::string project_path_lexical(const std::string &path,
                                         bool &escaped) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (start <= path.size()) {
    const size_t end = path.find('/', start);
    const std::string part = path.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    if (part.empty() || part == ".") {
    } else if (part == "..") {
      if (!parts.empty() && parts.back() != "..")
        parts.pop_back();
      else {
        escaped = true;
        return {};
      }
    } else {
      parts.push_back(part);
    }
    if (end == std::string::npos)
      break;
    start = end + 1;
  }

  std::string result;
  for (const std::string &part : parts) {
    if (!result.empty())
      result += "/";
    result += part;
  }
  if (result.size() == 2 && result[1] == ':') {
    return result + "/";
  }
  if (!path.empty() && path[0] == '/') {
    return result.empty() ? "/" : "/" + result;
  }
  return result;
}

inline bool project_path_is_absolute(const std::string &path) {
  return (!path.empty() && path[0] == '/') ||
         (path.size() >= 3 &&
          ((path[0] >= 'A' && path[0] <= 'Z') ||
           (path[0] >= 'a' && path[0] <= 'z')) &&
          path[1] == ':' && path[2] == '/');
}

inline char project_path_prefix_char(char value) {
#ifdef _WIN32
  if (value >= 'A' && value <= 'Z') {
    return static_cast<char>(value + ('a' - 'A'));
  }
#endif
  return value;
}

inline bool project_path_equal_prefix(const std::string &path,
                                      const std::string &root) {
  const std::string normalized_root = project_path_root_prefix(root);
  if (normalized_root.empty() || path.size() < normalized_root.size())
    return false;
  for (size_t i = 0; i < normalized_root.size(); ++i) {
    char left = project_path_prefix_char(path[i]);
    char right = project_path_prefix_char(normalized_root[i]);
    if (left != right)
      return false;
  }
  if (normalized_root == "/" ||
      (normalized_root.size() == 3 && normalized_root[2] == '/'))
    return true;
  return path.size() == normalized_root.size() ||
         path[normalized_root.size()] == '/';
}

enum class ProjectPathResolveStatus { Inside, Outside, Unresolved };

inline bool containment_status_allows(ProjectPathResolveStatus status) {
  return status == ProjectPathResolveStatus::Inside;
}

inline std::function<std::string(const std::string &)> &scheme_globalize_provider() {
  static std::function<std::string(const std::string &)> provider;
  return provider;
}

inline std::mutex &scheme_globalize_mutex() {
  static std::mutex mutex;
  return mutex;
}

inline void set_scheme_globalize_provider(std::function<std::string(const std::string &)> provider) {
  std::lock_guard<std::mutex> lock(scheme_globalize_mutex());
  scheme_globalize_provider() = std::move(provider);
}

inline bool project_path_globalize(const std::string &scheme_path,
                                   std::string &absolute_path) {
  absolute_path.clear();
  std::function<std::string(const std::string &)> provider;
  {
    std::lock_guard<std::mutex> lock(scheme_globalize_mutex());
    provider = scheme_globalize_provider();
  }
  if (!provider) {
    return false;
  }
  try {
    absolute_path = project_path_slashes(provider(scheme_path));
  } catch (...) {
    return false;
  }
  return !absolute_path.empty() && project_path_is_absolute(absolute_path);
}

#ifdef _WIN32
inline bool project_path_windows_reparse_point(
    const std::filesystem::path &component) {
  std::wstring native = component.wstring();
  for (wchar_t &c : native) {
    if (c == L'/') c = L'\\';
  }
  const HANDLE handle = ::CreateFileW(
      native.c_str(), 0,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
      OPEN_EXISTING,
      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return false;
  }
  std::vector<unsigned char> buffer(16 * 1024);
  DWORD bytes = 0;
  const BOOL ok = ::DeviceIoControl(
      handle, FSCTL_GET_REPARSE_POINT, nullptr, 0, buffer.data(),
      static_cast<DWORD>(buffer.size()), &bytes, nullptr);
  ::CloseHandle(handle);
  if (!ok || bytes < sizeof(uint32_t)) {
    return false;
  }
  uint32_t tag = 0;
  std::memcpy(&tag, buffer.data(), sizeof(tag));
  return tag == IO_REPARSE_TAG_MOUNT_POINT ||
         tag == IO_REPARSE_TAG_SYMLINK ||
         tag == IO_REPARSE_TAG_APPEXECLINK;
}
#endif

inline bool project_path_has_unresolved_symlink(
    const std::filesystem::path &path) {
  std::filesystem::path component = path;
  while (!component.empty()) {
    std::error_code ec;
    const std::filesystem::file_status status =
        std::filesystem::symlink_status(component, ec);
    if (!ec && std::filesystem::is_symlink(status)) {
      std::error_code target_ec;
      const std::filesystem::file_status target =
          std::filesystem::status(component, target_ec);
      if (target_ec || !std::filesystem::exists(target)) {
        return true;
      }
    }
#ifdef _WIN32
    if (project_path_windows_reparse_point(component)) {
      std::error_code target_ec;
      const std::filesystem::file_status target_status =
          std::filesystem::status(component, target_ec);
      if (target_ec || !std::filesystem::exists(target_status)) {
        return true;
      }
    }
#endif
    const std::filesystem::path parent = component.parent_path();
    if (parent == component) {
      break;
    }
    component = parent;
  }
  return false;
}

inline bool project_path_components_resolve(
    const std::filesystem::path &path, bool allow_file_final) {
  std::filesystem::path component = path;
  bool first = true;
  while (!component.empty()) {
    std::error_code ec;
    const std::filesystem::file_status status =
        std::filesystem::symlink_status(component, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
      return false;
    }
    if (!ec && std::filesystem::is_symlink(status)) {
      std::error_code target_ec;
      const std::filesystem::file_status target_status =
          std::filesystem::status(component, target_ec);
      if (target_ec || !std::filesystem::exists(target_status)) {
        return false;
      }
    } else if (std::filesystem::exists(status) &&
               (!std::filesystem::is_directory(status) &&
                (!first || !allow_file_final))) {
      return false;
    }
    const std::filesystem::path parent = component.parent_path();
    if (parent == component) {
      break;
    }
    component = parent;
    first = false;
  }
  return true;
}

inline ProjectPathResolveStatus project_path_resolve_status(
    const std::string &absolute_path, const std::string &absolute_root) {
  if (!project_path_is_absolute(absolute_path) ||
      !project_path_is_absolute(absolute_root)) {
    return ProjectPathResolveStatus::Unresolved;
  }
  const std::filesystem::path path(absolute_path);
  const std::filesystem::path root(absolute_root);
  if (!project_path_components_resolve(path, true) ||
      !project_path_components_resolve(root, false)) {
    return ProjectPathResolveStatus::Unresolved;
  }
  std::error_code ec;
  const std::filesystem::path canonical_root =
      std::filesystem::weakly_canonical(root, ec);
  if (ec)
    return ProjectPathResolveStatus::Unresolved;
  const std::filesystem::path canonical_path =
      std::filesystem::weakly_canonical(path, ec);
  if (ec)
    return ProjectPathResolveStatus::Unresolved;
  if (project_path_has_unresolved_symlink(canonical_root) ||
      project_path_has_unresolved_symlink(canonical_path)) {
    return ProjectPathResolveStatus::Unresolved;
  }
  const std::string root_str =
      project_path_root_prefix(canonical_root.generic_string());
  const std::string path_str =
      project_path_slashes(canonical_path.generic_string());
  return project_path_equal_prefix(path_str, root_str)
             ? ProjectPathResolveStatus::Inside
             : ProjectPathResolveStatus::Outside;
}

inline ProjectPath normalize_project_path(const std::string &raw,
                                           bool allow_user, bool allow_root) {
  const std::string input = project_path_slashes(raw);
  if (input.empty())
    return {{}, "path is empty"};

  if (project_path_is_absolute(input)) {
    std::string absolute_root;
    if (!project_path_globalize("res://", absolute_root)) {
      return {{}, "project root could not be resolved for absolute path validation"};
    }
    const std::string root_prefix = project_path_root_prefix(absolute_root);
    bool absolute_escaped = false;
    const std::string absolute = project_path_lexical(input, absolute_escaped);
    if (absolute_escaped || absolute.empty() ||
        !project_path_equal_prefix(absolute, root_prefix))
      return {{}, "absolute path is outside the project root"};
    const ProjectPathResolveStatus status =
        project_path_resolve_status(absolute, absolute_root);
    if (status == ProjectPathResolveStatus::Outside)
      return {{}, "absolute path resolves outside the project root"};
    if (status == ProjectPathResolveStatus::Unresolved)
      return {{}, "absolute path containment could not be resolved"};
    std::string relative = absolute.substr(root_prefix.size());
    if (!relative.empty() && relative[0] == '/')
      relative.erase(0, 1);
    if (relative.empty() && !allow_root)
      return {{}, "path must name an item below the project root"};
    return {"res://" + relative, {}};
  }

  std::string scheme;
  std::string body = input;
  const size_t scheme_end = input.find("://");
  if (scheme_end != std::string::npos) {
    scheme = input.substr(0, scheme_end);
    body = input.substr(scheme_end + 3);
    if (scheme != "res" && scheme != "user")
      return {{}, "unsupported path scheme"};
    if (scheme == "user" && !allow_user)
      return {{}, "user:// paths are not allowed for this operation"};
  } else if (input.find(':') != std::string::npos) {
    return {{}, "malformed or unsupported path scheme"};
  } else {
    scheme = "res";
  }

  bool escaped = false;
  const std::string clean = project_path_lexical(body, escaped);
  if (escaped)
    return {{}, "path escapes the namespace root"};
  if (clean.empty() && !allow_root)
    return {{}, "path must name an item below the namespace root"};

  std::string absolute_root;
  std::string absolute;
  const std::string namespace_root = scheme + "://";
  const std::string scheme_path = scheme + "://" + clean;
  if (!project_path_globalize(namespace_root, absolute_root) ||
      !project_path_globalize(scheme_path, absolute)) {
    return {{}, "path containment could not be resolved"};
  }
  const ProjectPathResolveStatus status =
      project_path_resolve_status(absolute, absolute_root);
  if (status == ProjectPathResolveStatus::Outside)
    return {{}, "path resolves outside the namespace root"};
  if (status == ProjectPathResolveStatus::Unresolved)
    return {{}, "path containment could not be resolved"};
  return {scheme_path, {}};
}

inline std::string current_project_root_path() {
  auto *settings = godot::ProjectSettings::get_singleton();
  if (!settings)
    return std::string();
  return project_path_root_prefix(
      util::to_std(settings->globalize_path("res://")));
}

} // namespace util
} // namespace game_develop_autopilot

#endif
