#include "services/gcp/request.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include "model/json_members.hpp"
#include "model/json_parse.hpp"
#include "model/json_text.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"

namespace gda {
namespace cli {
namespace services {
namespace gcp {
namespace {

using gda::cli::model::JsonValue;
using gda::cli::model::number_member;
using gda::cli::model::string_member;

std::string hex64(std::uint64_t value) {
  constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  for (int shift = 60; shift >= 0; shift -= 4) {
    out.push_back(kDigits[(value >> shift) & 0xFull]);
  }
  return out;
}

std::uint64_t random_u64() {
  std::uint64_t value = 0;
  if (!gda::cli::platform::crypto_random_bytes(&value, sizeof(value))) {
    throw std::runtime_error("cannot obtain cryptographically secure random bytes for traceparent");
  }
  return value;
}

std::string quote(std::string_view text) {
  std::string out;
  gda::cli::json::append_string(out, text);
  return out;
}

const JsonValue* member(const JsonValue& value, std::string_view key) {
  if (!value.is_object()) return nullptr;
  return value.find(key);
}

}  // namespace

std::string make_traceparent() {
  return "00-" + hex64(random_u64()) + hex64(random_u64()) + "-" + hex64(random_u64()) + "-01";
}

std::string build_request_frame(std::string_view method, const std::vector<RequestParam>& params,
                                std::string_view instance_id, int timeout_millis, std::string_view id,
                                std::string_view client_run_id, std::string_view client_project) {
  std::string frame = "{\"v\":1,\"kind\":\"request\",\"id\":";
  frame += quote(id);
  frame += ",\"instance_id\":";
  frame += quote(instance_id);
  frame += ",\"method\":";
  frame += quote(method);
  frame += ",\"params\":[";
  std::vector<const RequestParam*> sorted;
  sorted.reserve(params.size());
  for (const auto& param : params) sorted.push_back(&param);
  std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->key < b->key; });
  for (std::size_t index = 0; index < sorted.size(); ++index) {
    if (index > 0) frame.push_back(',');
    frame += "{\"key\":";
    json::append_string(frame, sorted[index]->key);
    frame += ",\"value\":";
    json::append_string(frame, sorted[index]->value);
    frame += "}";
  }
  frame += "],\"trace\":{\"traceparent\":";
  frame += quote(make_traceparent());
  frame += "},\"deadline_ms\":";
  frame += std::to_string(timeout_millis);
  if (!client_run_id.empty() || !client_project.empty()) {
    frame += ",\"client\":{\"run_id\":";
    frame += quote(client_run_id);
    frame += ",\"project\":";
    frame += quote(client_project);
    frame += "}";
  }
  frame += "}";
  return frame;
}

bool parse_response(std::string_view frame, Response& out) {
  out = Response();
  std::string error;
  if (!gda::cli::model::parse_json(frame, out.payload, error)) return false;
  out.status = string_member(out.payload, "status");
  out.method = string_member(out.payload, "method");
  const JsonValue* error_field = json_member(out.payload, "error");
  if (error_field != nullptr &&
      (!error_field->is_number() || !std::isfinite(error_field->as_number()) ||
       error_field->as_number() < static_cast<double>(std::numeric_limits<int>::min()) ||
       error_field->as_number() > static_cast<double>(std::numeric_limits<int>::max()))) {
    out = Response();
    return false;
  }
  out.error = error_field != nullptr ? static_cast<int>(error_field->as_number()) : 0;
  out.error_message = string_member(out.payload, "error_message");
  return true;
}

bool extract_result(const Response& response, JsonValue& out) {
  const JsonValue* params = member(response.payload, "params");
  if (params == nullptr || !params->is_array()) return false;
  for (const JsonValue& item : params->items()) {
    if (!item.is_object()) continue;
    const JsonValue* key = item.find("key");
    if (key == nullptr || !key->is_string() || key->as_string() != "result") continue;
    const JsonValue* value = item.find("value");
    if (value == nullptr || !value->is_string()) return false;
    std::string error;
    return gda::cli::model::parse_json(value->as_string(), out, error);
  }
  return false;
}

bool response_failed(const Response& response, std::string& message) {
  if (response.status == "ok" || response.status == "pending") return false;
  message = "native request " + (response.method.empty() ? std::string("call") : response.method) + " failed (status " +
            (response.status.empty() ? std::string("unknown") : response.status) + ", code " +
            std::to_string(response.error) + ")" +
            (response.error_message.empty() ? "" : ": " + response.error_message) + ".";
  return true;
}

}  // namespace gcp
}  // namespace services
}  // namespace cli
}  // namespace gda
