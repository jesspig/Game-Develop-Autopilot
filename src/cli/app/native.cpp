#include "app/native.hpp"

#include <atomic>
#include <chrono>
#include <string>
#include <utility>

#include "model/exit_codes.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/journal/cli_operation_log.hpp"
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
                       std::string_view client_run_id, std::string_view client_project,
                       const services::session::SessionRetryPolicy& retry_policy) {
  const int auth_timeout = auth_timeout_millis > 0 ? auth_timeout_millis : 1000;
  NativeCall call;
  std::string error;
  call.method = method;
  call.instance_id = instance_id;
  services::journal::CliOperationLog& journal = services::journal::CliOperationLog::instance();
  static std::atomic<std::uint64_t> counter{0};
  const std::uint64_t sequence = counter.fetch_add(1, std::memory_order_relaxed) + 1;
  const std::string id = journal.enabled()
                             ? services::journal::make_request_id(journal.run_id(), sequence)
                             : "gda-" + std::to_string(platform::process_current_pid()) + "-" +
                                   std::to_string(sequence);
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
  const int attempts = retry_policy.max_attempts > 0 ? retry_policy.max_attempts : 1;
  std::unique_ptr<services::session::Channel> channel;
  std::unique_ptr<services::session::Session> session;
  services::session::SessionError session_error;
  bool connection_failed = false;
  bool authenticated = false;
  for (int attempt = 0; attempt < attempts; ++attempt) {
    session.reset();
    channel.reset();
    session_error = services::session::SessionError();
    error.clear();
    if (factory) {
      channel = factory(endpoint, auth_timeout * 5, error);
    } else {
      std::unique_ptr<services::session::SocketChannel> socket(new services::session::SocketChannel());
      if (socket->connect(endpoint, auth_timeout * 5, error)) {
        channel.reset(socket.release());
      }
    }
    if (!channel) {
      connection_failed = true;
      session_error.failed = true;
      session_error.retryable = true;
      session_error.message =
          "native IPC connection failed (" + services::session::endpoint_label(endpoint) + "): " + error;
      session_error.suggestion = kSuggestion;
    } else {
      connection_failed = false;
      services::session::SessionLimits limits;
      limits.auth_timeout_millis = auth_timeout;
      limits.request_timeout_millis = request_timeout;
      session.reset(new services::session::Session(*channel, endpoint, limits));
      if (session->authenticate(session_error)) {
        authenticated = true;
        break;
      }
    }
    if (attempt + 1 < attempts &&
        services::session::should_retry_before_send(session_error)) {
      const int delay =
          retry_policy.backoff_millis > 0 ? retry_policy.backoff_millis * (attempt + 1) : 0;
      if (retry_policy.sleep_fn) retry_policy.sleep_fn(delay);
      continue;
    }
    break;
  }
  if (!authenticated) {
    call.message = session_error.message;
    call.suggestion = session_error.suggestion;
    call.request_sent = session_error.request_sent;
    if (connection_failed) {
      journal.connection_failed(call.message);
    } else {
      journal.auth_failed(call.message);
    }
    return finish(connection_failed ? "request_failed" : "auth_failed");
  }
  if (!session->request(frame, id, response_text, session_error)) {
    call.message = session_error.message;
    call.suggestion = session_error.suggestion;
    call.request_sent = session_error.request_sent;
    const bool timeout = session_error.message.find("timed out") != std::string::npos ||
                         session_error.message.find("timeout") != std::string::npos;
    return finish(timeout ? "timeout" : "response_failed");
  }
  call.request_sent = true;
  session->close();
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
