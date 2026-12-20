#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "model/json_value.hpp"
#include "services/gcp/request.hpp"
#include "services/session/session.hpp"

namespace gda {
namespace cli {
namespace app {

struct NativeCall {
  bool ok = false;
  int exit_code = 2;
  std::string message;
  std::string suggestion;
  bool request_sent = false;
  std::string request_id;
  std::string instance_id;
  std::string method;
  std::int64_t duration_ms = 0;
  model::JsonValue result;
  bool pending = false;
};

using ChannelFactory = std::function<std::unique_ptr<services::session::Channel>(
    const services::session::Endpoint&, int, std::string&)>;

NativeCall native_call(const services::session::Endpoint& endpoint, std::string method,
                       const std::vector<services::gcp::RequestParam>& params, std::string instance_id,
                       int timeout_millis, const ChannelFactory& factory = ChannelFactory(),
                       int auth_timeout_millis = 1000,
                       std::string_view client_run_id = std::string_view(),
                       std::string_view client_project = std::string_view(),
                       const services::session::SessionRetryPolicy& retry_policy =
                           services::session::SessionRetryPolicy());
}  // namespace app
}  // namespace cli
}  // namespace gda
