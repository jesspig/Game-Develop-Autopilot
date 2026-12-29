#include "runtime/game_scope_guard.hpp"

#include <gtest/gtest.h>

#include <stdexcept>

namespace guard = game_develop_autopilot::runtime::game_bridge;

TEST(GameScopeGuardTest, CleansUpOnException) {
  int cleaned = 0;
  try {
    auto g = guard::make_scope_exit_guard([&]() { ++cleaned; });
    (void)g;
    throw std::runtime_error("serialize failed");
  } catch (const std::runtime_error &) {
  }
  EXPECT_EQ(cleaned, 1);
}

TEST(GameScopeGuardTest, ReleaseTransfersOwnership) {
  int cleaned = 0;
  {
    auto g = guard::make_scope_exit_guard([&]() { ++cleaned; });
    g.release();
  }
  EXPECT_EQ(cleaned, 0);
}
