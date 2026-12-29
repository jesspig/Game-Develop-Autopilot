#include "ui/log_dock_line_cap.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "support/test_temp.hpp"
#include "ui/gda_log_dock.hpp"

namespace cap = game_develop_autopilot::ui_detail;

namespace {

void append_and_trim(std::vector<std::string> &paragraphs,
                     const std::string &line) {
  paragraphs.push_back(line);
  cap::trim_log_paragraphs(
      [&]() { return static_cast<int>(paragraphs.size()); },
      [&](int index) { paragraphs.erase(paragraphs.begin() + index); }, 5);
}

} // namespace

TEST(LogDockLineCapTest, DetailLinesAreCappedAfterEveryRecord) {
  std::vector<std::string> paragraphs;
  for (int i = 0; i < 6; ++i) {
    paragraphs.push_back("main " + std::to_string(i));
    paragraphs.push_back("detail " + std::to_string(i));
    cap::trim_log_paragraphs(
        [&]() { return static_cast<int>(paragraphs.size()); },
        [&](int index) { paragraphs.erase(paragraphs.begin() + index); }, 5);
  }
  EXPECT_LE(paragraphs.size(), 5u);
}

TEST(LogDockLineCapTest, RawTextBatchIsCapped) {
  std::vector<std::string> paragraphs;
  for (int i = 0; i < 20; ++i)
    paragraphs.push_back("raw " + std::to_string(i));
  cap::trim_log_paragraphs(
      [&]() { return static_cast<int>(paragraphs.size()); },
      [&](int index) { paragraphs.erase(paragraphs.begin() + index); }, 5);
  EXPECT_LE(paragraphs.size(), 5u);
}

TEST(LogDockLineCapTest, PerLineTrimmingKeepsLatestLines) {
  std::vector<std::string> paragraphs;
  for (int i = 0; i < 8; ++i) append_and_trim(paragraphs, "line " + std::to_string(i));
  ASSERT_EQ(paragraphs.size(), 5u);
  EXPECT_EQ(paragraphs.back(), "line 7");
}
TEST(LogDockLineCapTest, DefaultViewMatchesSelectorAndCountsPluginOperations) {
  using namespace game_develop_autopilot::log_dock_detail;
  EXPECT_EQ(0, kDefaultViewMode);
  EXPECT_TRUE(view_counts_plugin_operations(0));
  EXPECT_TRUE(view_counts_plugin_operations(1));
  EXPECT_FALSE(view_counts_plugin_operations(2));
  EXPECT_FALSE(view_counts_plugin_operations(3));
  EXPECT_FALSE(view_counts_plugin_operations(4));
}

TEST(LogDockLineCapTest, LatestEventsFileSkipsEmptyRunSegmentsAndHonorsLatestJson) {
  namespace fs = std::filesystem;
  const fs::path root = gda_test::test_temp_root() / "f5-dock-latest";
  std::error_code ec;
  fs::remove_all(root, ec);
  const fs::path runs = root / "debugger" / "runs";
  fs::create_directories(runs / "2026-12-30-00-00-00-empty", ec);
  fs::create_directories(runs / "2026-12-29-23-00-00-good", ec);
  const std::string good = game_develop_autopilot::normalize_path_separators(
      (runs / "2026-12-29-23-00-00-good" / "events.jsonl").u8string());
  {
    std::ofstream out(good, std::ios::binary);
    out << "{\"seq\":1}\n";
  }
  EXPECT_EQ(good,
            game_develop_autopilot::log_dock_detail::find_latest_events_file(game_develop_autopilot::normalize_path_separators(runs.u8string())));
  fs::create_directories(runs / "2026-12-28-01-00-00-active", ec);
  const std::string active = game_develop_autopilot::normalize_path_separators(
      (runs / "2026-12-28-01-00-00-active" / "events.jsonl").u8string());
  {
    std::ofstream out(active, std::ios::binary);
    out << "{\"seq\":2}\n";
  }
  {
    std::ofstream out(root / "debugger" / "latest.json", std::ios::binary);
    out << "{\"run_id\":\"2026-12-28-01-00-00-active\"}\n";
  }
  EXPECT_EQ(active,
            game_develop_autopilot::log_dock_detail::find_latest_events_file(game_develop_autopilot::normalize_path_separators(runs.u8string())));
  fs::remove_all(root, ec);
}

TEST(LogDockLineCapTest, JsonlTailIsBoundedAndStartsOnLineBoundary) {
  namespace fs = std::filesystem;
  const fs::path path = gda_test::test_temp_root() / "f5-dock-tail.jsonl";
  std::error_code ec;
  fs::remove_all(path, ec);
  {
    std::ofstream out(path, std::ios::binary);
    for (int i = 0; i < 2000; ++i)
      out << "line-" << i << "-" << std::string(90, 'x') << "\n";
  }
  const std::string tail =
      game_develop_autopilot::log_dock_detail::read_jsonl_tail(path.u8string(), 4096);
  EXPECT_LE(tail.size(), 4096u);
  EXPECT_NE(std::string::npos, tail.find("line-1999-"));
  EXPECT_EQ(std::string::npos, tail.find("line-0-"));
  EXPECT_EQ(0u, tail.find("line-"));
  fs::remove_all(path, ec);
}

TEST(LogDockLineCapTest, CollapseStatePersistsAcrossPollBatches) {
  using namespace game_develop_autopilot::log_dock_detail;
  OperationCollapseState state;
  const std::string key = operation_collapse_key(
      game_develop_autopilot::LogSeverity::Info, "test.type", "same");
  EXPECT_EQ(1, state.next(key));
  EXPECT_EQ(2, state.next(key));
  EXPECT_EQ(3, state.next(key));
  EXPECT_EQ(1, state.next(key + "-other"));
  EXPECT_EQ(2, state.next(key + "-other"));
  state.reset();
  EXPECT_EQ(1, state.next(key));
}
