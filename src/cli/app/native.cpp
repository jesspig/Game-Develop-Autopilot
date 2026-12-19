#include "app/native.hpp"

#include <chrono>
#include <string>
#include <utility>

#include "model/exit_codes.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/journal/cli_operation_log.hpp"
#include "services/session/daemon.hpp"
#include "services/session/socket_channel.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

constexpr char kSuggestion[] =
    "Retry with --id or --project, or check that the editor is running with the plugin enabled.";

}  // namespace

NativeCall native_call(const services::session::Endpoint& endpoint, std::string method,
                       const std::vector<services::gcp::RequestParam>& params, std::string instance_id,
                       int timeout_millis, const ChannelFactory& factory, int auth_timeout_millis,
                       std::string_view client_run_id, std::string_view client_project) {
  const int auth_timeout = auth_timeout_millis > 0 ? auth_timeout_millis : 1000;
  NativeCall call;
  std::string error;
  call.method = method;
  call.instance_id = instance_id;
  services::journal::CliOperationLog& journal = services::journal::CliOperationLog::instance();
  static std::uint64_t counter = 0;
  ++counter;
  const std::string id = journal.enabled()
                             ? services::journal::make_request_id(journal.run_id(), counter)
                             : "gda-" + std::to_string(platform::process_current_pid()) + "-" +
                                   std::to_string(counter);
  call.request_id = id;
  const int request_timeout = timeout_millis > 0 ? timeout_millis : 30000;
  const std::string frame = services::gcp::build_request_frame(
      method, params, instance_id, request_timeout, id, client_run_id, client_project);
  journal.request_prepared(id, method, request_timeout);
  const std::int64_t started = platform::clock_monotonic_millis();
  const auto finish = [&](const char* outcome) {
    call.duration_ms = platform::clock_monotonic_millis() - started;
    journal.request_outcome(id, outcome, call.request_sent, call.duration_ms, call.message);
    return call;
  };
  if (frame.size() > services::session::SessionLimits{}.max_frame_bytes) {
    call.exit_code = model::exit_value(model::ExitCode::kUsage);
    call.message = "native request exceeds the frame size limit";
    return finish("request_failed");
  }
  std::string response_text;
  bool have_response = false;
  thread_local services::session::DaemonConnection daemon_connection;
  thread_local std::string daemon_connection_key;
  thread_local std::string daemon_failed_key;
  if (!factory) {
    std::string daemon_env;
    const bool daemon_disabled =
        platform::env_get_non_empty("GDA_DAEMON", daemon_env) && daemon_env == "0";
    services::session::DaemonInfo daemon_info;
    if (!daemon_disabled &&
        services::session::daemon_load_info(services::session::daemon_default_info_path(),
                                            daemon_info) &&
        daemon_info.instance_id == instance_id &&
        services::session::daemon_is_alive(daemon_info)) {
      const std::string daemon_key =
          std::to_string(daemon_info.port) + ":" + daemon_info.instance_id;
      if (daemon_key != daemon_failed_key) {
        if (daemon_connection_key != daemon_key) {
          daemon_connection.close();
          daemon_connection_key = daemon_key;
          std::string open_error;
          if (!daemon_connection.open(daemon_info, open_error)) {
            daemon_failed_key = daemon_key;
          }
        }
        if (daemon_connection.connected()) {
          std::string daemon_error;
          const auto delivery = daemon_connection.request(frame, request_timeout, response_text, daemon_error);
          if (delivery == services::session::DaemonDelivery::Replied) {
            have_response = true;
            call.request_sent = true;
          } else {
            daemon_failed_key = daemon_key;
            if (delivery == services::session::DaemonDelivery::Unknown) {
              call.request_sent = true;
              call.message = daemon_error;
              call.suggestion = "Check the task or editor state before retrying.";
              return finish("response_failed");
            }
          }
        }
      }
    }
  }
  if (!have_response) {
    std::unique_ptr<services::session::Channel> channel;
    if (factory) {
      channel = factory(endpoint, auth_timeout * 5, error);
      if (!channel) {
        call.message =
            "native IPC connection failed (" + services::session::endpoint_label(endpoint) + "): " + error;
        call.suggestion = kSuggestion;
        journal.connection_failed(call.message);
        return finish("request_failed");
      }
    } else {
      std::unique_ptr<services::session::SocketChannel> socket(new services::session::SocketChannel());
      if (!socket->connect(endpoint, auth_timeout * 5, error)) {
        call.message =
            "native IPC connection failed (" + services::session::endpoint_label(endpoint) + "): " + error;
        call.suggestion = kSuggestion;
        journal.connection_failed(call.message);
        return finish("request_failed");
      }
      channel.reset(socket.release());
    }
    services::session::SessionLimits limits;
    limits.auth_timeout_millis = auth_timeout;
    limits.request_timeout_millis = request_timeout;
    services::session::Session session(*channel, endpoint, limits);
    services::session::SessionError session_error;
    if (!session.authenticate(session_error)) {
      call.message = session_error.message;
      call.suggestion = session_error.suggestion;
      call.request_sent = session_error.request_sent;
      journal.auth_failed(call.message);
      return finish("auth_failed");
    }
    if (!session.request(frame, id, response_text, session_error)) {
      call.message = session_error.message;
      call.suggestion = session_error.suggestion;
      call.request_sent = session_error.request_sent;
      const bool timeout = session_error.message.find("timed out") != std::string::npos ||
                           session_error.message.find("timeout") != std::string::npos;
      return finish(timeout ? "timeout" : "response_failed");
    }
    call.request_sent = true;
    session.close();
  }
  services::gcp::Response response;
  if (!services::gcp::parse_response(response_text, response)) {
    call.message = "the native IPC server returned a frame that is not valid JSON.";
    call.suggestion = kSuggestion;
    return finish("response_failed");
  }
  std::string failure;
  if (services::gcp::response_failed(response, failure)) {
    if (response.error != 0) call.exit_code = model::exit_value(model::exit_code_for_gcp_error(response.error));
    call.message = failure;
    call.suggestion = kSuggestion;
    call.request_sent = true;
    return finish("response_failed");
  }
  model::JsonValue result;
  if (!services::gcp::extract_result(response, result)) {
    call.message = "the native " + method + " response is malformed.";
    call.suggestion = kSuggestion;
    return finish("response_failed");
  }
  call.ok = true;
  call.exit_code = 0;
  call.pending = response.status == "pending";
  call.result = std::move(result);
  return finish("completed");
}

}  // namespace app
}  // namespace cli
}  // namespace gda
