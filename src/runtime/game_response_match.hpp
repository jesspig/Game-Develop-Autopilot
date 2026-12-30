#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <type_traits>

namespace game_develop_autopilot::runtime {

struct PendingResponseSnapshot {
  int32_t session_id = -1;
  std::string op;
};

template <typename Pending>
inline PendingResponseSnapshot snapshot_pending_response(Pending &pending) {
  std::lock_guard<decltype(pending.mtx)> lock(pending.mtx);
  return {pending.session_id, pending.op};
}

inline bool response_session_mismatches(const PendingResponseSnapshot &snapshot,
                                        int32_t session_id) {
  return snapshot.session_id >= 0 && session_id >= 0 &&
         snapshot.session_id != session_id;
}

inline bool response_op_mismatches(const PendingResponseSnapshot &snapshot,
                                   const std::string &response_op) {
  return !response_op.empty() && !snapshot.op.empty() &&
         response_op != snapshot.op;
}

} // namespace game_develop_autopilot::runtime
