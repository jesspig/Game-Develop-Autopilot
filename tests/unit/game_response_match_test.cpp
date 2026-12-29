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

#include "support/source_tree.hpp"

namespace {

std::string readback_source() {
  return gda_test::read_source("src/util/readback_util.cpp");
}

} // namespace

TEST(ReadbackUtilGuard, ExactEqualShortCircuitBeforeTolerance) {
  const std::string source = readback_source();
  const std::size_t fn = source.find("bool approx_equal(T a, T b)");
  ASSERT_NE(fn, std::string::npos);
  const std::size_t exact = source.find("if (da == db)", fn);
  ASSERT_NE(exact, std::string::npos);
  EXPECT_LT(exact, source.find("return std::abs(da - db) <= tolerance;", fn));
}

TEST(ReadbackUtilGuard, StaleTargetIsNotReportedAsNoop) {
  const std::string source = readback_source();
  EXPECT_EQ(source.find("value already at target (default)"), std::string::npos);
  EXPECT_EQ(source.find("return ReadbackStatus::NOOP;"), std::string::npos);
}

TEST(ReadbackUtilGuard, DumpsAreComputedLazily) {
  const std::string source = readback_source();
  EXPECT_EQ(source.find("std::string expected_dump ="), std::string::npos);
  EXPECT_EQ(source.find("std::string actual_dump ="), std::string::npos);
  EXPECT_NE(source.find("dump_value("), std::string::npos);
}
