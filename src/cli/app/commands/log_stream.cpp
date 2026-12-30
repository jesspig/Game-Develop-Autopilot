#include "app/commands/log_stream.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/commands/helpers.hpp"
#include "app/output.hpp"
#include "model/exit_codes.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/gcp/request.hpp"
#include "services/journal/cli_operation_log.hpp"
#include "services/session/session.hpp"
#include "services/session/socket_channel.hpp"
#include "services/target/target.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

using model::JsonValue;
using services::gcp::RequestParam;
using services::session::Session;
using services::session::SessionError;
using services::session::SessionLimits;
using services::session::SocketChannel;

struct StreamOptions {
  std::string source = "all";
  std::string severity = "all";
  bool redact = true;
  int duration_seconds = 10;
  std::size_t max_events = 0;
};

bool parse_positive(std::string_view text, std::uint64_t max_value, std::uint64_t& out) {
  if (text.empty()) return false;
  std::uint64_t value = 0;
  for (char ch : text) {
    if (ch < '0' || ch > '9') return false;
    const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
    if (value > (max_value - digit) / 10) return false;
    value = value * 10 + digit;
  }
  out = value;
  return true;
}

bool resolve_desensitize_enabled() {
  std::string value;
  if (!platform::env_get("GDA_DESENSITIZE", value) || value.empty()) return true;
  std::string normalized;
  normalized.reserve(value.size());
  for (unsigned char ch : value) {
    normalized.push_back(static_cast<char>(std::tolower(ch)));
  }
  return normalized != "0" && normalized != "false" && normalized != "off" &&
         normalized != "no" && normalized != "null";
}

bool parse_args(const std::vector<std::string>& args, StreamOptions& options,
                std::string& error) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    const auto eq = arg.find('=');
    const std::string key = eq == std::string::npos ? arg : arg.substr(0, eq);
    std::string value;
    if (eq != std::string::npos) {
      value = arg.substr(eq + 1);
    } else if (i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0) {
      value = args[++i];
    }
    if (key == "--source") {
      if (value != "all" && value != "editor" && value != "debugger" &&
          value != "plugin" && value != "cli") {
        error = "--source must be editor, debugger, plugin, cli or all";
        return false;
      }
      options.source = value;
    } else if (key == "--severity") {
      if (value != "all" && value != "error" && value != "warning") {
        error = "--severity must be error, warning or all";
        return false;
      }
      options.severity = value;
    } else if (key == "--redact") {
      if (value == "0" || value == "false" || value == "off") {
        options.redact = false;
      } else if (value == "1" || value == "true" || value == "on") {
        options.redact = true;
      } else {
        error = "--redact must be true or false";
        return false;
      }
    } else if (key == "--duration") {
      std::uint64_t parsed = 0;
      if (!parse_positive(value, 60, parsed) || parsed < 1) {
        error = "--duration must be an integer from 1 to 60";
        return false;
      }
      options.duration_seconds = static_cast<int>(parsed);
    } else if (key == "--max-events") {
      std::uint64_t parsed = 0;
      if (!parse_positive(value, 1000, parsed)) {
        error = "--max-events must be an integer from 0 to 1000";
        return false;
      }
      options.max_events = static_cast<std::size_t>(parsed);
    } else {
      error = "unexpected option " + key;
      return false;
    }
  }
  return true;
}

std::string string_member(const JsonValue& object, std::string_view key) {
  const JsonValue* value = object.find(key);
  if (value == nullptr || !value->is_string()) return std::string();
  return value->as_string();
}

bool extract_event_payload(const std::string& frame, JsonValue& out) {
  JsonValue doc;
  std::string error;
  if (!model::parse_json(frame, doc, error) || !doc.is_object()) return false;
  if (string_member(doc, "event_type") != "log.line") return false;
  const JsonValue* params = doc.find("params");
  if (params == nullptr || !params->is_array()) return false;
  for (const JsonValue& item : params->items()) {
    if (!item.is_object()) continue;
    if (string_member(item, "key") != "result") continue;
    const std::string raw = string_member(item, "value");
    return model::parse_json(raw, out, error) && out.is_object();
  }
  return false;
}

}  // namespace

int log_stream_command(const CommandContext& context,
                       const std::vector<std::string>& args) {
  StreamOptions options;
  options.redact = resolve_desensitize_enabled();
  std::string arg_error;
  if (!parse_args(args, options, arg_error)) {
    return report_failure(context, "log.stream", arg_error, "run gda log --help",
                          3, false, true);
  }
  const target::TargetResult resolution = target::resolve_native_target(
      selector_from(context.options), context.cwd, context.plugin_root);
  if (!resolution.ok) {
    return report_failure(context, "log.stream", resolution.failure.message,
                          resolution.failure.suggestion,
                          resolution.failure.exit_code, false, true);
  }
  if (!resolution.target.has_endpoint) {
    return report_failure(context, "log.stream",
                          "no native IPC endpoint is available; pass --socket or --id.",
                          std::string(), 2, false, true);
  }
  const services::session::Endpoint& endpoint = resolution.target.endpoint;
  const std::string identity = native_identity(resolution.target);
  services::journal::CliOperationLog& journal =
      services::journal::CliOperationLog::instance();
  static std::uint64_t counter = 0;
  ++counter;
  const std::string request_id = journal.enabled()
                                     ? services::journal::make_request_id(
                                           journal.run_id(), counter)
                                     : "gda-stream-" +
                                           std::to_string(
                                               platform::process_current_pid()) +
                                           "-" + std::to_string(counter);
  const std::int64_t started = platform::clock_monotonic_millis();
  const auto finish = [&](const char* outcome) {
    journal.request_outcome(request_id, outcome, true,
                            platform::clock_monotonic_millis() - started,
                            std::string());
  };
  SocketChannel channel;
  std::string connect_error;
  if (!channel.connect(endpoint, 5000, connect_error)) {
    journal.connection_failed("native IPC connection failed: " + connect_error);
    return report_failure(
        context, "log.stream",
        "native IPC connection failed (" +
            services::session::endpoint_label(endpoint) + "): " + connect_error,
        "Retry with --id or --project, or check that the editor is running with the plugin enabled.",
        2, false, true);
  }
  SessionLimits limits;
  limits.auth_timeout_millis = 1000;
  limits.request_timeout_millis = 5000;
  Session session(channel, endpoint, limits);
  SessionError error;
  if (!session.authenticate(error)) {
    journal.auth_failed(error.message);
    return report_failure(context, "log.stream", error.message, error.suggestion,
                          2, false, true);
  }
  std::vector<RequestParam> params = {
      {"source", options.source},
      {"severity", options.severity},
      {"redact", options.redact ? "true" : "false"},
  };
  const std::string subscribe_frame = services::gcp::build_request_frame(
      "log.subscribe", params, identity, 5000, request_id, journal.run_id(),
      journal.project_root());
  journal.request_prepared(request_id, "log.subscribe", 5000);
  std::string response_text;
  if (!session.request(subscribe_frame, request_id, response_text, error)) {
    finish("response_failed");
    return report_failure(context, "log.stream", error.message, error.suggestion,
                          error.request_sent ? 1 : 2, error.request_sent, true);
  }
  services::gcp::Response response;
  std::string failure;
  if (!services::gcp::parse_response(response_text, response) ||
      services::gcp::response_failed(response, failure)) {
    finish("response_failed");
    const int code = response.error == 0
                         ? 1
                         : model::exit_value(
                               model::exit_code_for_gcp_error(response.error));
    return report_failure(context, "log.stream",
                          failure.empty() ? "the log.subscribe response is malformed."
                                          : failure,
                          std::string(), code, true, true);
  }
  JsonValue subscribe_result;
  if (!services::gcp::extract_result(response, subscribe_result)) {
    finish("response_failed");
    return report_failure(context, "log.stream",
                          "the log.subscribe response is malformed.",
                          std::string(), 1, true, true);
  }
  std::string subscription_id = string_member(subscribe_result, "subscription_id");
  bool server_redacted = false;
  if (const JsonValue* redacted = subscribe_result.find("redacted")) {
    if (redacted->is_boolean()) server_redacted = redacted->as_boolean();
  }
  finish("completed");

  const std::int64_t stream_started = platform::clock_monotonic_millis();
  JsonValue events = JsonValue::array();
  bool truncated = false;
  const std::int64_t budget_ms =
      static_cast<std::int64_t>(options.duration_seconds) * 1000;
  while (true) {
    if (options.max_events > 0 && events.size() >= options.max_events) {
      truncated = true;
      break;
    }
    const std::int64_t elapsed = platform::clock_monotonic_millis() - stream_started;
    if (elapsed >= budget_ms) break;
    std::string frame;
    if (!session.read_event_frame(static_cast<int>(budget_ms - elapsed), frame,
                                  error)) {
      if (error.message.find("timed out") != std::string::npos) break;
      session.close();
      return report_failure(context, "log.stream", error.message,
                            std::string(), 1, true, true);
    }
    JsonValue entry;
    if (!extract_event_payload(frame, entry)) continue;
    events.push(std::move(entry));
  }
  const std::string unsubscribe_id = request_id + "-u";
  const std::string unsubscribe_frame = services::gcp::build_request_frame(
      "log.unsubscribe", {}, identity, 1000, unsubscribe_id,
      journal.run_id(), journal.project_root());
  journal.request_prepared(unsubscribe_id, "log.unsubscribe", 1000);
  const std::int64_t unsubscribe_started = platform::clock_monotonic_millis();
  std::string unsubscribe_response;
  SessionError unsubscribe_error;
  const bool unsubscribe_sent =
      session.request(unsubscribe_frame, unsubscribe_id, unsubscribe_response,
                      unsubscribe_error);
  std::string unsubscribe_failure;
  services::gcp::Response unsubscribe_result;
  if (!unsubscribe_sent) unsubscribe_failure = unsubscribe_error.message;
  else if (!services::gcp::parse_response(unsubscribe_response, unsubscribe_result) ||
           services::gcp::response_failed(unsubscribe_result, unsubscribe_failure)) {
    if (unsubscribe_failure.empty())
      unsubscribe_failure = "the log.unsubscribe response is malformed.";
  }
  session.close();
  if (!unsubscribe_failure.empty()) {
    journal.request_outcome(unsubscribe_id, "response_failed", unsubscribe_sent,
                            platform::clock_monotonic_millis() - unsubscribe_started,
                            unsubscribe_failure);
    return report_failure(context, "log.stream",
                          "log.unsubscribe failed: " + unsubscribe_failure,
                          std::string(), 1, unsubscribe_sent, true);
  }
  journal.request_outcome(unsubscribe_id, "completed", true,
                          platform::clock_monotonic_millis() - unsubscribe_started,
                          std::string());

  JsonValue data = JsonValue::object();
  data.set("subscription_id", JsonValue::string(subscription_id));
  data.set("source", JsonValue::string(options.source));
  data.set("severity", JsonValue::string(options.severity));
  data.set("redacted", JsonValue::boolean(server_redacted));
  data.set("events", std::move(events));
  data.set("truncated", JsonValue::boolean(truncated));
  data.set("duration_ms", JsonValue::number(static_cast<double>(
                              platform::clock_monotonic_millis() - stream_started)));
  write_payload(context, std::move(data), "log.stream", true);
  return 0;
}

}  // namespace app
}  // namespace cli
}  // namespace gda
