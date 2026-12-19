#include "runtime/error_cursor.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace cursor = game_develop_autopilot::runtime::error_cursor;

namespace {

cursor::GroupedErrorItem make_item(int64_t seq, const std::string &key) {
  cursor::GroupedErrorItem item;
  item.seq = seq;
  item.key = key;
  return item;
}

std::vector<cursor::GroupedErrorItem> scenario() {
  std::vector<cursor::GroupedErrorItem> errors;
  errors.push_back(make_item(5, "early-low-frequency"));
  for (int i = 0; i < 20; ++i) {
    const std::string key = "late-" + std::to_string(i);
    errors.push_back(make_item(21 + i * 2, key));
    errors.push_back(make_item(22 + i * 2, key));
  }
  return errors;
}

} // namespace

TEST(GroupedErrorPaginationTest, EarlyLowFrequencyGroupIsNeverLost) {
  const auto errors = scenario();
  ASSERT_EQ(errors.size(), 41u);
  std::vector<int64_t> covered;
  std::vector<std::string> seen_groups;
  int64_t since = 0;
  bool early_seen = false;
  for (int round = 0; round < 8; ++round) {
    std::vector<cursor::GroupedErrorItem> remaining;
    for (const auto &error : errors) {
      if (cursor::error_seq_after(error.seq, since))
        remaining.push_back(error);
    }
    if (remaining.empty())
      break;
    const auto page = cursor::page_grouped_errors(remaining, 20, 60);
    EXPECT_EQ(page.total_errors, remaining.size());
    EXPECT_LE(page.groups.size(), 20u);
    ASSERT_GT(page.next_seq, since);
    for (const auto &group : page.groups) {
      if (group.last_seq == 5)
        early_seen = true;
      EXPECT_GT(group.count, 0u);
      const std::string key = remaining[group.sample_index].key;
      EXPECT_EQ(std::find(seen_groups.begin(), seen_groups.end(), key),
                seen_groups.end());
      seen_groups.push_back(key);
    }
    for (const auto &error : remaining) {
      if (error.seq <= page.next_seq)
        covered.push_back(error.seq);
    }
    since = page.next_seq;
  }
  EXPECT_TRUE(early_seen);
  std::vector<int64_t> expected;
  for (const auto &error : errors)
    expected.push_back(error.seq);
  EXPECT_EQ(covered, expected);
  EXPECT_EQ(seen_groups.size(), 21u);
}

TEST(GroupedErrorPaginationTest, RepeatingSameCursorIsStableAndAdvancesOnNextSeq) {
  const auto errors = scenario();
  const auto first = cursor::page_grouped_errors(errors, 20, 60);
  const auto repeated = cursor::page_grouped_errors(errors, 20, 60);
  ASSERT_EQ(first.groups.size(), repeated.groups.size());
  for (std::size_t i = 0; i < first.groups.size(); ++i) {
    EXPECT_EQ(first.groups[i].count, repeated.groups[i].count);
    EXPECT_EQ(first.groups[i].last_seq, repeated.groups[i].last_seq);
  }
  EXPECT_EQ(first.next_seq, repeated.next_seq);
  EXPECT_EQ(first.next_seq, 40);

  std::vector<cursor::GroupedErrorItem> remaining;
  for (const auto &error : errors) {
    if (cursor::error_seq_after(error.seq, first.next_seq))
      remaining.push_back(error);
  }
  EXPECT_EQ(remaining.size(), 20u);
  const auto second = cursor::page_grouped_errors(remaining, 20, 60);
  EXPECT_FALSE(cursor::grouped_page_uses_window(20, second.total_groups));
  EXPECT_EQ(second.next_seq, 60);
  std::vector<cursor::GroupedErrorItem> tail;
  for (const auto &error : remaining) {
    if (cursor::error_seq_after(error.seq, second.next_seq))
      tail.push_back(error);
  }
  EXPECT_TRUE(tail.empty());
  EXPECT_EQ(second.total_errors, 20u);
}

TEST(GroupedErrorPaginationTest, UntruncatedGroupsKeepWholeGroupCounts) {
  std::vector<cursor::GroupedErrorItem> errors;
  errors.push_back(make_item(3, "a"));
  errors.push_back(make_item(4, "a"));
  errors.push_back(make_item(7, "b"));
  const auto page = cursor::page_grouped_errors(errors, 20, 10);
  EXPECT_FALSE(cursor::grouped_page_uses_window(20, page.total_groups));
  ASSERT_EQ(page.groups.size(), 2u);
  EXPECT_EQ(page.total_errors, 3u);
  EXPECT_EQ(page.next_seq, 7);
  std::size_t total = 0;
  for (const auto &group : page.groups)
    total += group.count;
  EXPECT_EQ(total, 3u);
}
