#include "services/target/installation.hpp"

#include <string>
#include <vector>

#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"

namespace gda {
namespace cli {
namespace services {
namespace target {
namespace {

constexpr char kProjectRootName[] = ".gda";
constexpr char kMarkerName[] = "install.json";

bool valid_scope_marker(std::string_view project, InstallState& state) {
  const std::string data_root = platform::path_join(std::string(project), kProjectRootName);
  const std::string marker = platform::path_join(data_root, kMarkerName);
  if (!platform::fs_exists(marker)) {
    state = InstallState::kInvalid;
    return false;
  }
  state = InstallState::kInvalid;
  const std::string godot_marker = platform::path_join(std::string(project), "project.godot");
  const std::string unity_marker = platform::path_join(platform::path_join(std::string(project), "ProjectSettings"), "ProjectVersion.txt");
  if (!platform::fs_exists(godot_marker) && !platform::fs_exists(unity_marker)) return false;
  std::string text;
  std::string error;
  if (!platform::fs_read_file(marker, text, error)) return false;
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
      static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
    text.erase(0, 3);
  }
  model::JsonValue doc;
  if (!model::parse_json(text, doc, error) || !doc.is_object()) return false;
  const model::JsonValue* schema = doc.find("schema_version");
  const model::JsonValue* scope = doc.find("scope");
  if (schema == nullptr || scope == nullptr || !schema->is_number() ||
      schema->as_number() != 1.0 || !scope->is_string() || scope->as_string() != "project") {
    return false;
  }
  state = InstallState::kProject;
  return true;
}

}  // namespace

InstallState project_install_state(std::string_view project_root) {
  if (project_root.empty()) return InstallState::kInvalid;
  InstallState state = InstallState::kInvalid;
  if (!valid_scope_marker(project_root, state)) return InstallState::kInvalid;
  return state;
}

bool find_godot_project_root(std::string_view start, std::string& root) {
  root.clear();
  if (start.empty()) return false;
  std::string dir = platform::path_absolute(start);
  if (!platform::fs_is_directory(dir)) dir = platform::path_parent(dir);
  while (!dir.empty()) {
    const std::string godot_marker = platform::path_join(dir, "project.godot");
    const std::string unity_marker = platform::path_join(platform::path_join(dir, "ProjectSettings"), "ProjectVersion.txt");
    if (platform::fs_exists(godot_marker) || platform::fs_exists(unity_marker)) {
      root = dir;
      return true;
    }
    const std::string parent = platform::path_parent(dir);
    if (parent.empty() || parent == dir) break;
    dir = parent;
  }
  return false;
}

InstallationContext inspect_executable(std::string_view exe) {
  InstallationContext context;
  const std::string bin = platform::path_parent(exe);
  const std::string data = platform::path_parent(bin);
  const std::string project = platform::path_parent(data);
  const bool layout = platform::path_filename(bin) == "bin" &&
                      platform::path_filename(data) == kProjectRootName && !project.empty();
  if (!layout) {
    context.error = "GDA CLI must run from a project-local .gda/bin/gda executable; install GDA into the project first";
    return context;
  }
  const InstallState state = project_install_state(project);
  if (state == InstallState::kInvalid) {
    context.error = "invalid GDA project installation marker: " + platform::path_join(data, kMarkerName);
    return context;
  }
  if (state == InstallState::kProject) {
    context.project_local = true;
    context.root = data;
    context.project_root = project;
    return context;
  }
  return context;
}

InstallationContext executable_installation() {
  std::string exe;
  if (!platform::process_executable_path(exe)) {
    InstallationContext context;
    context.error = "unable to resolve the GDA CLI executable path";
    return context;
  }
  return inspect_executable(exe);
}

std::string active_executable_error() { return executable_installation().error; }

std::string local_project_root_for_index(std::string_view plugin_root) {
  const InstallationContext context = executable_installation();
  if (!context.project_local || context.root.empty()) return std::string();
  if (platform::path_key(plugin_root) != platform::path_key(context.root)) return std::string();
  return context.project_root;
}

std::string plugin_index_root() {
  const InstallationContext context = executable_installation();
  if (!context.error.empty() || !context.project_local) return std::string();
  return context.root;
}

std::string cli_home_for_plugin_root(std::string_view plugin_root) {
  const InstallationContext context = executable_installation();
  if (context.project_local && platform::path_key(plugin_root) == platform::path_key(context.root)) {
    return platform::path_join(context.root, "cli");
  }
  return std::string();
}

}  // namespace target
}  // namespace services
}  // namespace cli
}  // namespace gda
