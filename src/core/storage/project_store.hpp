#ifndef GDA_PROJECT_STORE_HPP
#define GDA_PROJECT_STORE_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace game_develop_autopilot {

struct IpcEndpointEntry {
  std::string kind{"unix"};
  std::string path;
  std::string name;
  std::string host;
  int port{0};
  std::string token;
  std::string protocol{"gcp-native"};
  std::string framing{"length-prefixed-json"};
  std::string auth{"token"};
  int version{1};
  std::uint64_t dev{0};
  std::uint64_t ino{0};
  int pid{0};
  std::int64_t created_at{0};
  bool present{false};
};

struct EndpointTable {
  IpcEndpointEntry ipc;
};

enum class InstallScopeState { kGlobal, kProject, kInvalid };

class ProjectStore {
public:
  static std::string root_dir();
  static InstallScopeState install_state(const std::string &project_path);
  static std::string root_dir_for_project(const std::string &project_path);
  static std::string project_dir(const std::string &project_name,
                                 const std::string &project_path);
  static std::string global_config_path();
  static std::string project_config_path(const std::string &project_path);
  static std::vector<std::string> instance_file_paths(const std::string &project_path = "");
  static std::string instance_dir(const std::string &project_path);

  static std::string project_dir_name(const std::string &project_name,
                                      const std::string &project_path);
  static std::string project_path_hash(const std::string &project_path);
  static std::string sanitize_project_name(const std::string &project_name);

private:
  static std::string project_dir_for_path(const std::string &project_path);
};

} // namespace game_develop_autopilot

#endif
