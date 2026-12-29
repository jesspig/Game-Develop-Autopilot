#include "runtime/runtime_cancellation.hpp"

#include <gtest/gtest.h>

using game_develop_autopilot::runtime_ops_detail::CancellationOrderState;
using game_develop_autopilot::runtime_ops_detail::ErrorBreakSuppression;
using game_develop_autopilot::runtime_ops_detail::finish_cancellation_under_lock;

TEST(RuntimeCancellationTest, SuppressionRestoredBeforeNewDispatchSeesClearedPending) {
  ErrorBreakSuppression suppression;
  ASSERT_TRUE(suppression.acquire());
  CancellationOrderState state;
  bool first_owner_for_new_eval = false;
  finish_cancellation_under_lock(state, 1, [&]() { suppression.release(); });
  first_owner_for_new_eval = suppression.acquire();
  EXPECT_TRUE(state.restored);
  EXPECT_TRUE(state.pending_cleared);
  EXPECT_TRUE(first_owner_for_new_eval);
  EXPECT_EQ(suppression.owners(), 1);
  EXPECT_TRUE(suppression.release());
  EXPECT_EQ(suppression.owners(), 0);
}
