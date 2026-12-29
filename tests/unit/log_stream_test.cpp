#include "core/control/log_stream.hpp"

#include <algorithm>
#include <chrono>
#include <system_error>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support/test_temp.hpp"

namespace gda {
namespace control {
namespace {

struct Fixture {
  std::filesystem::path root;
  std::error_code ec;
  std::uint64_t serial = 0;

  Fixture() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root = gda_test::test_temp_root() /
           ("gda-log-stream-test-" + std::to_string(stamp) + "-" +
            std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(root, ec);
  }

  ~Fixture() { std::filesystem::remove_all(root, ec); }

  std::string write(const std::string& relative, const std::string& text,
                    bool append = true) {
    const auto path = root / relative;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary |
                                (append ? std::ios::app : std::ios::trunc));
    out << text;
    out.flush();
    return path.parent_path().filename().string();
  }
};

TEST(LogStreamTest, PrimeAndIncrementalDelivery) {
  Fixture fixture;
  const std::string segment =
      fixture.write("editor-output/segments/seg-a/output.log", "old line\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(1, "editor", "all", true, error)) << error;
  EXPECT_EQ(stream.subscription_count(), 1u);
  EXPECT_TRUE(stream.poll(1000).empty());

  fixture.write("editor-output/segments/seg-a/output.log",
                "{\"severity\":\"error\",\"type\":\"debugger.error\","
                "\"message\":\"boom\",\"request_id\":\"req-1\"}\nplain line\n");
  const std::vector<LogStreamItem> first = stream.poll(1300);
  ASSERT_EQ(first.size(), 2u);
  EXPECT_EQ(first[0].source, "editor");
  EXPECT_EQ(first[0].segment, segment);
  EXPECT_EQ(first[0].offset, 9u);
  EXPECT_EQ(first[0].severity, "error");
  EXPECT_EQ(first[0].type, "debugger.error");
  EXPECT_EQ(first[0].request_id, "req-1");
  EXPECT_EQ(first[1].severity, "info");
  EXPECT_EQ(first[1].offset, first[0].offset + first[0].line.size() + 1);
  EXPECT_TRUE(stream.poll(1600).empty());

  fixture.write("editor-output/segments/seg-a/output.log", "partial");
  EXPECT_TRUE(stream.poll(1900).empty());
  fixture.write("editor-output/segments/seg-a/output.log", " done\n");
  const std::vector<LogStreamItem> second = stream.poll(2200);
  ASSERT_EQ(second.size(), 1u);
  EXPECT_EQ(second[0].line, "partial done");
}

TEST(LogStreamTest, RedactsStructuredAndPlainText) {
  Fixture fixture;
  fixture.write("debugger/runs/run-a/events.jsonl", "initial\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(7, "debugger", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  fixture.write("debugger/runs/run-a/events.jsonl",
                "{\"severity\":\"error\",\"message\":\"token=ABC123\","
                "\"token\":\"SECRET_VALUE\",\"note\":\"<REDACTED>\"}\n");
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_TRUE(items[0].redacted);
  EXPECT_EQ(items[0].message.find("ABC123"), std::string::npos);
  EXPECT_EQ(items[0].line.find("SECRET_VALUE"), std::string::npos);
  EXPECT_EQ(items[0].line.find("<REDACTED>"), std::string::npos);
  EXPECT_NE(items[0].line.find("[redacted]"), std::string::npos);

  stream.close_connection(7);
  EXPECT_EQ(stream.subscription_count(), 0u);
  ASSERT_TRUE(stream.subscribe(8, "debugger", "all", false, error)) << error;
  EXPECT_TRUE(stream.poll(1600).empty());
  fixture.write("debugger/runs/run-a/events.jsonl",
                "{\"severity\":\"error\",\"token\":\"SECRET_VALUE\"}\n");
  const std::vector<LogStreamItem> plain = stream.poll(1900);
  ASSERT_EQ(plain.size(), 1u);
  EXPECT_FALSE(plain[0].redacted);
  EXPECT_NE(plain[0].line.find("SECRET_VALUE"), std::string::npos);
}

TEST(LogStreamTest, SeverityFilterAndLifecycle) {
  Fixture fixture;
  fixture.write("cli/operations/runs/run-a/events.jsonl",
                "{\"severity\":\"info\",\"message\":\"ok\"}\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(3, "cli", "error", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  fixture.write("cli/operations/runs/run-a/events.jsonl",
                "{\"severity\":\"error\",\"message\":\"failed\"}\n");
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_EQ(items[0].message, "failed");
  EXPECT_TRUE(stream.unsubscribe(3));
  EXPECT_FALSE(stream.unsubscribe(3));
  EXPECT_FALSE(stream.subscribe(4, "unknown", "all", true, error));
  EXPECT_FALSE(stream.subscribe(4, "cli", "fatal", true, error));
}

TEST(LogStreamTest, ContinuesAfterSegmentRotation) {
  Fixture fixture;
  fixture.write("operations/sessions/seg-a/events.jsonl",
                "{\"severity\":\"info\",\"message\":\"old\"}\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(5, "plugin", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  std::filesystem::remove_all(fixture.root / "operations/sessions/seg-a", fixture.ec);
  fixture.write("operations/sessions/seg-b/events.jsonl",
                "{\"severity\":\"error\",\"message\":\"new\"}\n");
  const auto new_file = fixture.root / "operations/sessions/seg-b/events.jsonl";
  ASSERT_FALSE(fixture.ec) << fixture.ec.message();
  ASSERT_TRUE(std::filesystem::is_regular_file(new_file, fixture.ec)) << fixture.ec.message();
  ASSERT_GT(std::filesystem::file_size(new_file, fixture.ec), 0u);
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_EQ(items[0].segment, "seg-b");
  EXPECT_EQ(items[0].message, "new");
  EXPECT_GT(items[0].dropped, 0u);
}

TEST(LogStreamTest, PreservesTopLevelDataAndRedactsNestedSensitiveKeys) {
  Fixture fixture;
  fixture.write("operations/sessions/seg-top/events.jsonl", "initial\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(11, "plugin", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  fixture.write("operations/sessions/seg-top/events.jsonl",
                "{\"severity\":\"info\",\"type\":\"operation.step\","
                "\"data\":{\"stage\":\"prepare\",\"token\":\"TOP_SECRET\"}}\n");
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_TRUE(items[0].redacted);
  EXPECT_NE(items[0].line.find("\"stage\":\"prepare\""), std::string::npos);
  EXPECT_EQ(items[0].line.find("TOP_SECRET"), std::string::npos);
  EXPECT_NE(items[0].line.find("\"token\":\"[redacted]\""), std::string::npos);
  EXPECT_EQ(items[0].line.find("\"data\":\"[redacted]\""), std::string::npos);
}

TEST(LogStreamTest, LegacyMarkerCleanedInMessageAndOversizedLineNotEmitted) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-marker/output.log", "initial\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(17, "editor", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  const std::string oversized = "{\"severity\":\"error\",\"message\":\"" +
                                std::string(LogStream::kMaxLineBytes + 64, 'x') + "\"}\n";
  fixture.write("editor-output/segments/seg-marker/output.log",
                oversized +
                "{\"severity\":\"error\",\"message\":\"<REDACTED>\","
                "\"token\":\"<REDACTED>\"}\n");
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_GT(items[0].dropped, 0u);
  EXPECT_TRUE(items[0].redacted);
  EXPECT_EQ(items[0].message.find("<REDACTED>"), std::string::npos);
  EXPECT_EQ(items[0].line.find("<REDACTED>"), std::string::npos);
  EXPECT_NE(items[0].message.find("[redacted]"), std::string::npos);
}

TEST(LogStreamTest, EscapedQuotesDoNotCorruptPlainText) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-esc/output.log", "initial\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(19, "editor", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  const std::string line =
      "prefix {\"note\":\"foo \\\"token\\\":\\\"SECRET\\\"\"} suffix\n";
  fixture.write("editor-output/segments/seg-esc/output.log", line);
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_EQ(items[0].message, line.substr(0, line.size() - 1));
  EXPECT_FALSE(items[0].redacted);
}

TEST(LogStreamTest, TruncatedSegmentBelowCursorResetsAndDeliversFreshLines) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-trunc/output.log",
                std::string(120, 'a') + "\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(23, "editor", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  fixture.write("editor-output/segments/seg-trunc/output.log", "fresh line\n", false);
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_EQ(items[0].message, "fresh line");
  EXPECT_GT(items[0].dropped, 0u);
  EXPECT_TRUE(stream.poll(1600).empty());
  fixture.write("editor-output/segments/seg-trunc/output.log", "next line\n");
  const std::vector<LogStreamItem> after = stream.poll(1900);
  ASSERT_EQ(after.size(), 1u);
  EXPECT_EQ(after[0].message, "next line");
}

TEST(LogStreamTest, SourceAllDoesNotStarveLaterSources) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-a/output.log", "init\n");
  fixture.write("debugger/runs/run-a/events.jsonl", "init\n");
  fixture.write("operations/sessions/seg-a/events.jsonl", "init\n");
  fixture.write("cli/operations/runs/run-a/events.jsonl", "init\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(1, "all", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());

  const std::string many_lines = [] {
    std::string text;
    for (int i = 0; i < 40; ++i) text += "line\n";
    return text;
  }();
  fixture.write("editor-output/segments/seg-a/output.log", many_lines);
  fixture.write("debugger/runs/run-a/events.jsonl", many_lines);
  fixture.write("operations/sessions/seg-a/events.jsonl", many_lines);
  fixture.write("cli/operations/runs/run-a/events.jsonl", many_lines);
  const std::vector<LogStreamItem> items = stream.poll(1300);
  EXPECT_EQ(items.size(), LogStream::kMaxItemsPerTick);
  EXPECT_GT(std::count_if(items.begin(), items.end(), [](const LogStreamItem& item) {
              return item.source == "editor";
            }), 0);
  EXPECT_GT(std::count_if(items.begin(), items.end(), [](const LogStreamItem& item) {
              return item.source == "debugger";
            }), 0);
  EXPECT_GT(std::count_if(items.begin(), items.end(), [](const LogStreamItem& item) {
              return item.source == "plugin";
            }), 0);
  EXPECT_GT(std::count_if(items.begin(), items.end(), [](const LogStreamItem& item) {
              return item.source == "cli";
            }), 0);
}

TEST(LogStreamTest, NoisySubscriptionDoesNotStarveLaterSubscription) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-a/output.log", "init\n");
  fixture.write("debugger/runs/run-a/events.jsonl", "init\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(1, "editor", "all", true, error)) << error;
  ASSERT_TRUE(stream.subscribe(2, "debugger", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());

  std::string many_lines;
  for (int i = 0; i < 40; ++i) many_lines += "line\n";
  fixture.write("editor-output/segments/seg-a/output.log", many_lines);
  fixture.write("debugger/runs/run-a/events.jsonl", "late line\n");
  const std::vector<LogStreamItem> items = stream.poll(1300);
  EXPECT_GT(std::count_if(items.begin(), items.end(), [](const LogStreamItem& item) {
              return item.connection_id == 1;
            }), 0u);
  EXPECT_GT(std::count_if(items.begin(), items.end(), [](const LogStreamItem& item) {
              return item.connection_id == 2 && item.message == "late line";
            }), 0u);
}

TEST(LogStreamTest, DuplicateKeyJsonKeepsStructuredFields) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-dup/output.log", "init\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(29, "editor", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  fixture.write("editor-output/segments/seg-dup/output.log",
                "{\"severity\":\"error\",\"message\":\"first\","
                "\"message\":\"second\",\"request_id\":\"req-dup\"}\n");
  const std::vector<LogStreamItem> items = stream.poll(1300);
  ASSERT_EQ(items.size(), 1u);
  EXPECT_EQ(items[0].severity, "error");
  EXPECT_EQ(items[0].request_id, "req-dup");
}

TEST(LogStreamTest, DisappearedEmptySegmentResetsCursor) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-gone/output.log", "first\nsecond\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(31, "editor", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  std::filesystem::remove_all(fixture.root / "editor-output/segments/seg-gone",
                              fixture.ec);
  ASSERT_FALSE(fixture.ec);
  EXPECT_TRUE(stream.poll(1300).empty());
  fixture.write("editor-output/segments/seg-gone/output.log",
                "first\nsecond\nthird\n", false);
  const std::vector<LogStreamItem> items = stream.poll(1600);
  ASSERT_EQ(items.size(), 3u);
  EXPECT_EQ(items[0].message, "first");
  EXPECT_EQ(items[2].message, "third");
}

TEST(LogStreamTest, ResubscribePreservesCursorsAndSequence) {
  Fixture fixture;
  fixture.write("editor-output/segments/seg-sub/output.log", "first\n");
  LogStream stream(fixture.root.string());
  std::string error;
  ASSERT_TRUE(stream.subscribe(37, "editor", "all", true, error)) << error;
  EXPECT_TRUE(stream.poll(1000).empty());
  fixture.write("editor-output/segments/seg-sub/output.log", "second\n");
  const std::vector<LogStreamItem> first = stream.poll(1300);
  ASSERT_EQ(first.size(), 1u);
  ASSERT_EQ(first[0].seq, 1u);

  ASSERT_TRUE(stream.subscribe(37, "editor", "all", true, error)) << error;
  fixture.write("editor-output/segments/seg-sub/output.log", "third\n");
  const std::vector<LogStreamItem> second = stream.poll(1500);
  ASSERT_EQ(second.size(), 1u);
  EXPECT_EQ(second[0].message, "third");
  EXPECT_EQ(second[0].seq, 2u);
}

} // namespace
} // namespace control
} // namespace gda
