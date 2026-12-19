#include "runtime/error_cursor.hpp"

#include <gtest/gtest.h>

namespace cursor = game_develop_autopilot::runtime::error_cursor;

TEST(ErrorCursorTest, NextSeqUsesMaxReturnedWhenAvailable) {
  EXPECT_EQ(cursor::next_error_seq(60, 100), 60);
  EXPECT_EQ(cursor::next_error_seq(0, 100), 100);
  EXPECT_TRUE(cursor::error_seq_after(61, 60));
  EXPECT_FALSE(cursor::error_seq_after(60, 60));
}

TEST(ErrorCursorTest, GroupedTruncatedPageAdvancesToReturnedWindowEnd) {
  const int64_t next = cursor::grouped_next_seq(20, 21, true, 5, 60, 100);
  EXPECT_EQ(next, 60);
  EXPECT_GT(next, 5);
}

TEST(ErrorCursorTest, GroupedWindowIsChosenOnlyWhenGroupsExceedLimit) {
  EXPECT_TRUE(cursor::grouped_page_uses_window(20, 21));
  EXPECT_FALSE(cursor::grouped_page_uses_window(20, 20));
  EXPECT_FALSE(cursor::grouped_page_uses_window(-1, 21));
  EXPECT_EQ(cursor::grouped_window_size(20, 41), 20u);
  EXPECT_EQ(cursor::grouped_window_size(20, 7), 7u);
  EXPECT_EQ(cursor::grouped_window_size(-1, 41), 41u);
}

TEST(ErrorCursorTest, FullGroupSetUsesReturnedMaxSeq) {
  EXPECT_EQ(cursor::grouped_next_seq(20, 20, false, 0, 60, 100), 60);
  EXPECT_EQ(cursor::grouped_next_seq(-1, 21, true, 5, 60, 100), 60);
}
