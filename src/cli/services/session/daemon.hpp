#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "platform/net.hpp"

namespace gda {
namespace cli {
namespace services {
namespace target {
struct ResolvedTarget;
}
namespace session {

struct DaemonInfo {
  std::uint16_t port = 0;
  std::string token;
  std::int64_t pid = 0;
  std::string instance_id;
};

std::string daemon_default_info_path();
std::string daemon_info_path(const std::string &cli_home);
bool daemon_load_info(const std::string &path, DaemonInfo &out);
bool daemon_store_info(const std::string &path, const DaemonInfo &info);
bool daemon_clear_info(const std::string &path, const DaemonInfo &expected);
bool daemon_is_alive(const DaemonInfo &info);

enum class DaemonDelivery { NotSent, Unknown, Replied };

class DaemonConnection {
 public:
  DaemonConnection() = default;
  ~DaemonConnection();
  DaemonConnection(const DaemonConnection &) = delete;
  DaemonConnection &operator=(const DaemonConnection &) = delete;
  bool open(const DaemonInfo &info, std::string &error);
  DaemonDelivery request(const std::string &frame, int timeout_millis,
               std::string &response, std::string &error);
  void close();
  bool connected() const { return connected_; }

 private:
  platform::SocketHandle handle_ = platform::net_invalid_handle();
  bool connected_ = false;
};

DaemonDelivery daemon_try_request(const DaemonInfo &info, const std::string &frame,
                        int timeout_millis, std::string &response,
                        std::string &error);
bool daemon_request_shutdown(const DaemonInfo &info);
int daemon_run_for_target(const target::ResolvedTarget &target,
                          const std::string &info_path);
int daemon_main_command(const std::vector<std::string> &args);

}
}
}
}
