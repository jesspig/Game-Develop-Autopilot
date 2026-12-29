#pragma once

#include <cstdint>
#include <string>

namespace game_develop_autopilot::runtime::game_bridge {

inline constexpr int kGameTreeMaxDepth = 64;
inline constexpr int64_t kGameTreeMaxNodes = 2000;

struct TreeWalkState {
  std::string out;
  int64_t count = 0;
  bool truncated = false;
};

inline bool tree_walk_node_allowed(TreeWalkState &state, int depth,
                                   int64_t child_count) {
  if (state.truncated) return false;
  if (depth > kGameTreeMaxDepth) {
    state.truncated = true;
    return false;
  }
  if (depth == kGameTreeMaxDepth && child_count > 0) {
    state.truncated = true;
    state.out += std::string(static_cast<size_t>(depth) * 2, ' ') +
                 "(max depth " + std::to_string(kGameTreeMaxDepth) + ")\n";
    return false;
  }
  if (state.count >= kGameTreeMaxNodes) {
    state.truncated = true;
    return false;
  }
  return true;
}

} // namespace game_develop_autopilot::runtime::game_bridge
