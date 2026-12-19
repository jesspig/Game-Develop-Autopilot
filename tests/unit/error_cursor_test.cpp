#include "runtime/error_cursor.hpp"

#include <gtest/gtest.h>

namespace cursor = game_develop_autopilot::runtime::error_cursor;

TEST(ErrorCursorTest, NextSeqUsesMaxReturnedWhenAvailable) {
  EXPECT_EQ(cursor::next_error_seq(60, 100), 60);
  EXPECT_EQ(cursor::next_error_seq(0, 100), 100);
  EXPECT_TRUE(cursor::error_seq_after(61, 60));
  EXPECT_FALSE(cursor::error_seq_after(60, 60));
}

TEST(ErrorCursorTest, GroupTruncationDoesNotAdvancePastUnreturnedGroups) {
  const int64_t next = cursor::grouped_next_seq(20, 21, false, 0, 60, 100);
  EXPECT_EQ(next, 0);
  EXPECT_LE(next, 5);
}

TEST(ErrorCursorTest, GroupTruncationWithSinceSeqKeepsCursorAtSinceSeq) {
  const int64_t next = cursor::grouped_next_seq(20, 21, true, 5, 60, 100);
  EXPECT_EQ(next, 5);
  EXPECT_LE(next, 5);
}

TEST(ErrorCursorTest, FullGroupSetUsesReturnedMaxSeq) {
  EXPECT_EQ(cursor::grouped_next_seq(20, 20, false, 0, 60, 100), 60);
  EXPECT_EQ(cursor::grouped_next_seq(-1, 21, true, 5, 60, 100), 60);
}