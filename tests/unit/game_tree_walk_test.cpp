#include "runtime/game_tree_walk.hpp"

#include <gtest/gtest.h>

#include <string>

namespace tree = game_develop_autopilot::runtime::game_bridge;

namespace {

void simulate_deep_tree(tree::TreeWalkState &state, int depth, int64_t width) {
  if (depth > tree::kGameTreeMaxDepth + 2) return;
  if (!tree::tree_walk_node_allowed(state, depth, width)) return;
  state.out += std::to_string(depth) + "\n";
  state.count++;
  for (int64_t i = 0; i < width && depth < 80; ++i)
    simulate_deep_tree(state, depth + 1, width);
}

} // namespace

TEST(GameTreeWalkTest, DeepTreeIsBoundedAndReportsTruncation) {
  tree::TreeWalkState state;
  simulate_deep_tree(state, 0, 3);
  EXPECT_TRUE(state.truncated);
  EXPECT_LE(state.count, tree::kGameTreeMaxNodes);
  EXPECT_LT(state.out.size(), 20000u);
}
