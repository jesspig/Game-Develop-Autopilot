#include "runtime/game_response_match.hpp"

#include <gtest/gtest.h>

#include <mutex>
#include <string>

namespace match = game_develop_autopilot::runtime;

namespace {

struct CountingMutex {
  mutable std::mutex mtx;
  mutable int lock_count = 0;
  void lock() const {
    ++lock_count;
    mtx.lock();
  }
  void unlock() const { mtx.unlock(); }
};

struct FakePending {
  mutable CountingMutex mtx;
  int32_t session_id = 7;
  std::string op = "eval";
};

} // namespace

TEST(GameResponseMatchTest, SnapshotHoldsPendingMutex) {
  FakePending pending;
  const auto snapshot = match::snapshot_pending_response(pending);
  EXPECT_EQ(pending.mtx.lock_count, 1);
  EXPECT_EQ(snapshot.session_id, 7);
  EXPECT_EQ(snapshot.op, "eval");
}

TEST(GameResponseMatchTest, MismatchChecksUseSnapshot) {
  match::PendingResponseSnapshot snapshot{7, "eval"};
  EXPECT_FALSE(match::response_session_mismatches(snapshot, 7));
  EXPECT_FALSE(match::response_session_mismatches(snapshot, -1));
  EXPECT_TRUE(match::response_session_mismatches(snapshot, 8));
  EXPECT_FALSE(match::response_op_mismatches(snapshot, ""));
  EXPECT_FALSE(match::response_op_mismatches(snapshot, "eval"));
  EXPECT_TRUE(match::response_op_mismatches(snapshot, "status"));
}
