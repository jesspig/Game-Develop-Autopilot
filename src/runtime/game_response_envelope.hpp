#ifndef GDA_RUNTIME_GAME_RESPONSE_ENVELOPE_HPP
#define GDA_RUNTIME_GAME_RESPONSE_ENVELOPE_HPP

#include "util/json_value.hpp"

#include <utility>

namespace game_develop_autopilot {
namespace runtime {
namespace response_envelope {

inline constexpr const char *kTransportFields[] = {"wrapped", "next_seq"};

inline bool has_transport_field(const game_develop_autopilot::util::JsonValue &game_body) {
  for (const char *key : kTransportFields) {
    if (game_body.Find(key) != nullptr)
      return true;
  }
  return false;
}

inline game_develop_autopilot::util::JsonValue carry_transport_fields(const game_develop_autopilot::util::JsonValue &game_body,
                                             game_develop_autopilot::util::JsonValue payload) {
  if (!game_body.IsObject() || !has_transport_field(game_body))
    return payload;
  if (!payload.IsObject()) {
    game_develop_autopilot::util::JsonValue envelope(game_develop_autopilot::util::JsonValue::object_tag);
    envelope["result"] = std::move(payload);
    payload = std::move(envelope);
  }
  for (const char *key : kTransportFields) {
    const game_develop_autopilot::util::JsonValue *value = game_body.Find(key);
    if (value != nullptr && !payload.Contains(key))
      payload[key] = *value;
  }
  return payload;
}

} // namespace response_envelope
} // namespace runtime
} // namespace game_develop_autopilot

#endif
