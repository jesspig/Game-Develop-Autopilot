#ifndef GDA_SERVER_ERROR_RESPONSE_HPP
#define GDA_SERVER_ERROR_RESPONSE_HPP

#include <string>

#include "core/protocol/gcp_envelope.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace server_error_response {

inline std::string request_id_from_frame(const util::JsonValue &doc) {
  const util::JsonValue *id = doc.Find("id");
  if (id == nullptr || !id->IsString()) {
    return std::string();
  }
  return id->GetString();
}

inline gda::gcp::GcpEnvelope build(const util::JsonValue &doc,
                                   const std::string &instance_id,
                                   gda::gcp::ErrorCode error,
                                   const std::string &message,
                                   const std::string &traceparent,
                                   const std::string &fallback_id) {
  const std::string request_id = request_id_from_frame(doc);
  const std::string response_id =
      request_id.empty() ? fallback_id : ("r-" + request_id);
  gda::gcp::GcpEnvelope envelope;
  envelope.v = gda::gcp::kEnvelopeVersion;
  envelope.kind = gda::gcp::Kind::response;
  envelope.id = response_id.size() <= gda::gcp::kMaxIdLength
                    ? response_id
                    : response_id.substr(0, gda::gcp::kMaxIdLength);
  envelope.instance_id = instance_id;
  envelope.method = "hello";
  const util::JsonValue *method = doc.Find("method");
  if (method != nullptr && method->IsString() &&
      gda::gcp::is_known_method(method->GetString())) {
    envelope.method = method->GetString();
  }
  envelope.trace.traceparent = traceparent;
  envelope.status = gda::gcp::Status::error;
  envelope.error = error;
  envelope.error_message = message;
  envelope.request_id = request_id.empty() ? fallback_id : request_id;
  return envelope;
}

} // namespace server_error_response
} // namespace game_develop_autopilot

#endif
