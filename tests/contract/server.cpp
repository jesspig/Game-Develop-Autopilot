#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>

#include "core/control/control_service.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "core/control/job_service.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "core/transport/ipc_transport.hpp"
#include "util/json_value.hpp"

namespace {

using namespace gda;
using game_develop_autopilot::util::JsonValue;
namespace ipc_transport = game_develop_autopilot::ipc_transport;

JsonValue load_json(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  if (!input.good()) {
    throw std::runtime_error("contract fixture not found: " + path.generic_string());
  }
  const std::string text((std::istreambuf_iterator<char>(input)),
                         std::istreambuf_iterator<char>());
  return JsonValue::Parse(text);
}

class FixtureSink final : public control::InvocationSink {
public:
  FixtureSink(const std::filesystem::path &dir, const std::string &mode)
      : mode_(mode) {
    if (mode != "ok" && mode != "error" && mode != "pending") {
      throw std::runtime_error("fixture mode must be ok, error or pending");
    }
    const auto response = load_json(dir / "result_ok.json");
    const auto &encoded = response.At("params")[0].At("value").GetString();
    payload = JsonValue::Parse(encoded).At("payload").GetString();
    const auto failure = load_json(dir / "result_error.json");
    error_ = gcp::error_from_numeric(static_cast<int>(failure.At("error").GetInt()));
    message_ = failure.At("error_message").GetString();
  }

  control::InvocationResult dispatch(const control::InvocationRequest &request) override {
    control::InvocationResult result;
    traceparent = request.traceparent;
    if (mode_ == "error") {
      result.status = gcp::Status::error;
      result.error = error_;
      result.error_message = message_;
    } else if (mode_ == "pending") {
      result.status = gcp::Status::pending;
      result.task_id = "task-" + request.request_id;
    } else {
      result.payload = payload;
      result.artifact = control::make_artifact(payload, request.request_id);
    }
    return result;
  }

  std::string payload;
  std::string traceparent;

private:
  std::string mode_;
  gcp::ErrorCode error_;
  std::string message_;
};

} // namespace

int main(int argc, char **argv) {
  try {
    const std::filesystem::path fixture_dir =
        argc > 1 ? std::filesystem::path(argv[1])
                 : std::filesystem::path("tests/contract/fixtures");
    const auto auth = load_json(fixture_dir / "auth_request.json");
    const auto run = load_json(fixture_dir / "program_run.json");
    const auto &token = auth.At("params").At("gda_token").GetString();
    const auto &instance_id = run.At("instance_id").GetString();
    FixtureSink sink(fixture_dir, argc > 2 ? argv[2] : "ok");
    if (token.empty() || instance_id.empty()) {
      std::cerr << "contract fixtures lack a token or instance_id" << std::endl;
      return 1;
    }

    ipc_transport::IpcTransport transport;
    std::string error;
    if (!transport.listen_tcp("127.0.0.1", 0, token, error)) {
      std::cerr << "listen failed: " << error << std::endl;
      return 1;
    }

    control::ControlService service;
    control::GcpDispatcher dispatcher(service, instance_id, &sink);
    transport.set_line_handler(
        [&](std::uint64_t connection_id, const std::string &text) {
          sink.traceparent.clear();
          const auto result = dispatcher.handle_frame(connection_id, text);
          if (!result.response_text.empty()) {
            transport.queue_line(connection_id, result.response_text);
          }
          if (result.state == control::DispatchState::awaiting) {
            const control::TaskKey key{instance_id, 0, result.task_id};
            service.jobs().set_result(key, sink.payload, control::SystemClock{}.now_ms());
          }
          if (!sink.traceparent.empty() && result.status != gcp::Status::error) {
            dispatcher.publish_event("task.updated", sink.payload, connection_id,
                                     sink.traceparent, result.task_id, result.request_id);
          }
          for (const auto &event : dispatcher.drain_events()) {
            transport.queue_line(event.connection_id, event.frame);
          }
        });

    std::cout << "gda_contract_server port=" << transport.port() << std::endl;
    while (transport.is_listening()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    transport.stop();
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "gda_contract_server: " << failure.what() << std::endl;
    return 1;
  }
}
