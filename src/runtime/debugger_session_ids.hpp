#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

namespace game_develop_autopilot::debugger_ops {

inline bool append_unique_session_id(std::vector<int32_t> &ids, int32_t id) {
  if (std::find(ids.begin(), ids.end(), id) != ids.end()) return false;
  ids.push_back(id);
  return true;
}

template <typename IsActive, typename OnDead>
inline std::vector<int32_t> prune_session_ids(const std::vector<int32_t> &ids,
                                              IsActive &&is_active,
                                              OnDead &&on_dead) {
  std::vector<int32_t> kept;
  kept.reserve(ids.size());
  for (int32_t id : ids) {
    if (is_active(id))
      kept.push_back(id);
    else
      on_dead(id);
  }
  return kept;
}

} // namespace game_develop_autopilot::debugger_ops
