#include "ui/log_dock_line_cap.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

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
