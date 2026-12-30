#include "runtime/debugger_session_ids.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace ids = game_develop_autopilot::debugger_ops;

TEST(DebuggerSessionIdsTest, SetupRejectsDuplicateSession) {
  std::vector<int32_t> sessions;
  EXPECT_TRUE(ids::append_unique_session_id(sessions, 7));
  EXPECT_FALSE(ids::append_unique_session_id(sessions, 7));
  EXPECT_TRUE(ids::append_unique_session_id(sessions, 8));
  EXPECT_EQ(sessions, (std::vector<int32_t>{7, 8}));
}

TEST(DebuggerSessionIdsTest, PruneRemovesExitedSessionsAndReportsCleanup) {
  std::vector<int32_t> dead;
  const std::vector<int32_t> live = ids::prune_session_ids(
      {7, 8, 9}, [](int32_t id) { return id != 8; },
      [&](int32_t id) { dead.push_back(id); });
  EXPECT_EQ(live, (std::vector<int32_t>{7, 9}));
  EXPECT_EQ(dead, (std::vector<int32_t>{8}));
}
