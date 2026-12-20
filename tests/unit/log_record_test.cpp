#include <gtest/gtest.h>

#include <system_error>
#include <filesystem>
#include <fstream>
#include <string>

#include "core/observability/log_record.hpp"
#include "support/test_temp.hpp"

namespace {

using game_develop_autopilot::LogSourceKind;
using game_develop_autopilot::LogTailCursor;
using game_develop_autopilot::read_jsonl_new;
using game_develop_autopilot::read_text_new;

std::string make_line(int seq, const std::string &message) {
  return "{\"seq\":" + std::to_string(seq) +
         ",\"ts_ms\":1000,\"severity\":\"info\",\"type\":\"cli.command\",\"message\":\"" +
         message + "\"}";
}

TEST(LogRecordTest, JsonlIncrementalAndSeqDedup) {
  const auto root = gda_test::test_temp_root() / "log-record-incremental";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root, ec);
  const std::string path = (root / "events.jsonl").string();
  {
    std::ofstream out(path);
    out << make_line(1, "a") << "\n" << make_line(2, "b") << "\n";
  }
  LogTailCursor cursor;
  const auto first = read_jsonl_new(cursor, path, "run-1", LogSourceKind::Cli);
  ASSERT_EQ(first.size(), 2u);
  EXPECT_EQ(first[0].message, "a");
  EXPECT_EQ(first[1].seq, 2u);
  EXPECT_TRUE(read_jsonl_new(cursor, path, "run-1", LogSourceKind::Cli).empty());
  {
    std::ofstream out(path);
    out << make_line(1, "a") << "\n" << make_line(2, "b") << "\n"
        << make_line(2, "dup") << "\n" << make_line(3, "c") << "\n";
  }
  const auto third = read_jsonl_new(cursor, path, "run-1", LogSourceKind::Cli);
  ASSERT_EQ(third.size(), 1u);
  EXPECT_EQ(third[0].message, "c");
  std::filesystem::remove_all(root, ec);
}

TEST(LogRecordTest, SegmentSwitchResetsCursor) {
  const auto root = gda_test::test_temp_root() / "log-record-segment";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root, ec);
  const std::string path = (root / "events.jsonl").string();
  {
    std::ofstream out(path);
    out << make_line(1, "old") << "\n";
  }
  LogTailCursor cursor;
  ASSERT_EQ(read_jsonl_new(cursor, path, "run-1", LogSourceKind::Debugger).size(), 1u);
  const auto again = read_jsonl_new(cursor, path, "run-2", LogSourceKind::Debugger);
  ASSERT_EQ(again.size(), 1u);
  EXPECT_EQ(again[0].message, "old");
  EXPECT_EQ(again[0].source, LogSourceKind::Debugger);
  std::filesystem::remove_all(root, ec);
}

TEST(LogRecordTest, TextIncremental) {
  LogTailCursor cursor;
  const auto first = read_text_new(cursor, "output.log", "seg-1", "alpha\nbeta\n");
  ASSERT_EQ(first.size(), 2u);
  EXPECT_EQ(first[0].message, "alpha");
  EXPECT_EQ(cursor.bytes_read, 11u);
  EXPECT_TRUE(read_text_new(cursor, "output.log", "seg-1", "alpha\nbeta\n").empty());
  const auto more = read_text_new(cursor, "output.log", "seg-1", "alpha\nbeta\ngamma\n");
  ASSERT_EQ(more.size(), 1u);
  EXPECT_EQ(more[0].message, "gamma");
  const auto rotated = read_text_new(cursor, "output.log", "seg-2", "alpha\nbeta\ngamma\n");
  EXPECT_EQ(rotated.size(), 3u);
}

} // namespace
