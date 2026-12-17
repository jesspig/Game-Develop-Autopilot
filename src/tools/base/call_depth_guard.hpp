#ifndef GDA_CALL_DEPTH_GUARD_HPP
#define GDA_CALL_DEPTH_GUARD_HPP

#include <cstdint>

namespace game_develop_autopilot {
namespace meta_detail {

inline bool call_depth_exceeds(int64_t current_depth, int64_t max_depth) {
  return current_depth >= max_depth;
}

} // namespace meta_detail
} // namespace game_develop_autopilot

#endif
