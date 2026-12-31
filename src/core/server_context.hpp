#ifndef GDA_SERVER_CONTEXT_HPP
#define GDA_SERVER_CONTEXT_HPP

#include <cstdint>
#include <string>

#include <functional>
#include <memory>

#include "command_queue.hpp"
#include "config.hpp"
#include "composition/executor.hpp"
#include "core/transport/ipc_waiters.hpp"
#include "core/storage/project_store.hpp"

namespace gda {
namespace control {

class ControlService;
class GcpDispatcher;
class InvocationSink;
class LogStream;

} // namespace control
} // namespace gda

namespace game_develop_autopilot {


class ServerContext {
public:
  ServerContext(CommandQueue &queue);
  ~ServerContext();

  static ServerContext *instance();

  void set_executor(composition::Executor executor) { executor_ = std::move(executor); }

  void configure_action_catalog(
      std::string catalog_json,
      std::function<int(const game_develop_autopilot::util::JsonValue &, bool, std::string &)> gate);

  bool start();
  void stop();
  void pump();

  int get_port() const;
  const std::string &get_host() const;
  bool is_running() const;

  const std::string &last_error() const { return last_error_; }

private:
  CommandQueue &queue_;
  composition::Executor executor_;
  std::unique_ptr<gda::control::ControlService> gcp_control_;
  std::unique_ptr<gda::control::InvocationSink> gcp_sink_;
  std::unique_ptr<gda::control::GcpDispatcher> gcp_dispatcher_;
  std::unique_ptr<gda::control::LogStream> log_stream_;
  IpcWaiterSet ipc_waiters_;
  int port_ = 0;
  std::string host_ = "127.0.0.1";
  bool running_ = false;
  bool instance_started_ = false;
  std::string last_error_;
  std::string instance_id_;
  std::string gcp_instance_id_;
  std::string ipc_token_;
  bool legacy_transport_env_refused_{false};

  void rollback_start();
  bool write_instance_record();
  void remove_instance_record();
  static bool legacy_transport_env_set();
  static std::string legacy_transport_env_refusal();
};

} // namespace game_develop_autopilot

#endif