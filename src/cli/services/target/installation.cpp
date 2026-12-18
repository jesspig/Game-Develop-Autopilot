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

constexpr char kGlobalRootName[] = ".game-develop-autopilot";
constexpr char kProjectRootName[] = ".gda";
constexpr char kMarkerName[] = "install.json";

bool valid_scope_marker(std::string_view project, InstallState& state) {
  const std::string data_root = platform::path_join(std::string(project), kProjectRootName);
  const std::string marker = platform::path_join(data_root, kMarkerName);
  if (!platform::fs_exists(marker)) {
    state = InstallState::kGlobal;
    return true;
  }
  state = InstallState::kInvalid;
  if (!platform::fs_exists(platform::path_join(std::string(project), "project.godot"))) return false;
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

std::string global_index_root() {
  std::string home;
  if (!platform::env_get_non_empty("GDA_HOME", home)) home = platform::env_home_directory();
  if (home.empty()) return std::string();
  return platform::path_join(home, kGlobalRootName);
}

}  // namespace

InstallState project_install_state(std::string_view project_root) {
  InstallState state = InstallState::kGlobal;
  if (project_root.empty() || !valid_scope_marker(project_root, state)) return InstallState::kInvalid;
  return state;
}

bool find_godot_project_root(std::string_view start, std::string& root) {
  root.clear();
  if (start.empty()) return false;
  std::string dir = platform::path_absolute(start);
  if (!platform::fs_is_directory(dir)) dir = platform::path_parent(dir);
  while (!dir.empty()) {
    if (platform::fs_exists(platform::path_join(dir, "project.godot"))) {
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
    context.root = global_index_root();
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
  context.root = global_index_root();
  return context;
}

InstallationContext executable_installation() {
  std::string exe;
  if (!platform::process_executable_path(exe)) {
    InstallationContext context;
    context.root = global_index_root();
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
  if (!context.error.empty()) return std::string();
  return context.root;
}

std::string cli_home_for_plugin_root(std::string_view plugin_root) {
  const InstallationContext context = executable_installation();
  if (context.project_local && platform::path_key(plugin_root) == platform::path_key(context.root)) {
    return platform::path_join(context.root, "cli");
  }
  std::string home;
  if (platform::env_get_non_empty("GDA_CLI_HOME", home)) return platform::path_absolute(home);
  return platform::path_join(plugin_root, "cli");
}

}  // namespace target
}  // namespace services
}  // namespace cli
}  // namespace gda