#pragma once

#include <string>
#include <string_view>

namespace gda {
namespace cli {
namespace services {
namespace target {

enum class InstallState { kGlobal, kProject, kInvalid };

struct InstallationContext {
  bool project_local = false;
  std::string root;
  std::string project_root;
  std::string error;
};

InstallState project_install_state(std::string_view project_root);
bool find_godot_project_root(std::string_view start, std::string& root);
InstallationContext inspect_executable(std::string_view executable);
InstallationContext executable_installation();
std::string active_executable_error();
std::string plugin_index_root();
std::string cli_home_for_plugin_root(std::string_view plugin_root);
std::string local_project_root_for_index(std::string_view plugin_root);

}  // namespace target
}  // namespace services
}  // namespace cli
}  // namespace gda