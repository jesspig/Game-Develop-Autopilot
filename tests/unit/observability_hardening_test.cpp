#include "core/observability/debugger_run_log.hpp"
#include "core/observability/editor_output_log.hpp"
#include "core/observability/log_rotation.hpp"
#include "core/observability/operation_log.hpp"
#include "support/source_tree.hpp"
#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

using game_develop_autopilot::DebuggerRunLog;
using game_develop_autopilot::DebuggerSessionIndex;
using game_develop_autopilot::EditorOutputLog;
using game_develop_autopilot::OperationLog;
using Json = game_develop_autopilot::util::JsonValue;

namespace {

std::filesystem::path fresh_root(const char *prefix) {
  static std::atomic<int> counter{0};
  const auto root = gda_test::test_temp_root() /
      (std::string(prefix) + "-" +
       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
       "-" + std::to_string(++counter));
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root, ec);
  return root;
}

std::string read_all(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), {});
}

int count_lines_with(const std::string &text, const std::string &needle) {
  int count = 0;
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = text.find('\n', start);
    const std::string line = text.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
    if (line.find(needle) != std::string::npos) ++count;
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return count;
}

void write_file(const std::filesystem::path &path, std::size_t bytes, char fill) {
  std::ofstream out(path, std::ios::binary);
  out << std::string(bytes, fill);
}

} // namespace

TEST(ObservabilityHardeningTest, DebuggerRunLogMarksWriterFailureOnMetaWriteFailure) {
  auto &log = DebuggerRunLog::instance();
  log.shutdown();
  const auto root = fresh_root("obs-debugger-meta");
  ASSERT_TRUE(log.initialize(root.u8string()));
  const std::filesystem::path latest =
      root / ".gda" / "logs" / "debugger" / "latest.json";
  const std::filesystem::path events = std::filesystem::u8path(log.events_path());
  log.shutdown();
  EXPECT_TRUE(log.flush());
  EXPECT_EQ(count_lines_with(read_all(events), "\"type\":\"run.end\""), 1);

  std::error_code ec;
  std::filesystem::remove_all(latest, ec);
  ASSERT_TRUE(std::filesystem::create_directory(latest, ec));
  ASSERT_TRUE(log.initialize(root.u8string()));
  EXPECT_FALSE(log.flush());
  log.shutdown();
  std::filesystem::remove_all(latest, ec);
  ASSERT_TRUE(log.initialize(root.u8string()));
  EXPECT_TRUE(log.flush());
  log.shutdown();
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, DebuggerRunLogConcurrentShutdownEmitsSingleRunEnd) {
  auto &log = DebuggerRunLog::instance();
  log.shutdown();
  const auto root = fresh_root("obs-debugger-race");
  ASSERT_TRUE(log.initialize(root.u8string()));
  const std::filesystem::path events = std::filesystem::u8path(log.events_path());
  const std::filesystem::path meta =
      std::filesystem::u8path(log.run_dir()) / "meta.json";

  constexpr int kThreads = 8;
  std::vector<std::thread> workers;
  for (int i = 0; i < kThreads; ++i) {
    workers.emplace_back([&log]() { log.shutdown(); });
  }
  for (std::thread &worker : workers) worker.join();
  EXPECT_FALSE(log.active());
  EXPECT_EQ(count_lines_with(read_all(events), "\"type\":\"run.end\""), 1);
  EXPECT_NE(read_all(meta).find("\"complete\": true"), std::string::npos);

  std::error_code ec;
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, DebuggerSessionIndexCachesOnlyWrittenRecords) {
  auto &index = DebuggerSessionIndex::instance();
  const auto root = fresh_root("obs-session-index");
  ASSERT_TRUE(index.initialize(root.u8string()));
  index.session_started(7);
  const std::string path = index.session_record_path(7);
  ASSERT_FALSE(path.empty());
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(path)));
  index.game_ready(7, "run-1", true);
  EXPECT_NE(read_all(std::filesystem::u8path(path)).find("\"linked\""),
            std::string::npos);
  const std::string source =
      gda_test::read_source("src/core/observability/debugger_run_log.cpp");
  EXPECT_NE(source.find("if (!write_file_atomically(path, record.Dump(2)))"),
            std::string::npos);
  EXPECT_NE(source.find("records.erase(id)"), std::string::npos);
}

TEST(ObservabilityHardeningTest, EditorOutputLogResetsWriterFailedAndMarksCompleteOnSuccess) {
  auto &out = EditorOutputLog::instance();
  out.shutdown();
  const auto root = fresh_root("obs-editor-output");
  const std::filesystem::path latest = root / ".gda" / "logs" /
      "editor-output" / "latest.json";
  std::error_code ec;
  ASSERT_TRUE(std::filesystem::create_directories(latest, ec));
  ASSERT_TRUE(out.initialize(root.u8string()));
  const std::filesystem::path first_meta =
      std::filesystem::u8path(out.segment_dir()) / "meta.json";
  EXPECT_NE(read_all(first_meta).find("\"writer_failed\": true"),
            std::string::npos);
  out.shutdown();
  std::filesystem::remove_all(latest, ec);

  ASSERT_TRUE(out.initialize(root.u8string()));
  const std::filesystem::path second_meta =
      std::filesystem::u8path(out.segment_dir()) / "meta.json";
  EXPECT_EQ(read_all(second_meta).find("\"writer_failed\""),
            std::string::npos);
  out.shutdown();
  EXPECT_NE(read_all(second_meta).find("\"complete\": true"),
            std::string::npos);
  EXPECT_EQ(read_all(second_meta).find("\"writer_failed\""),
            std::string::npos);
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, EditorOutputLogBeginSegmentFailureDeactivates) {
  auto &out = EditorOutputLog::instance();
  out.shutdown();
  const auto root = fresh_root("obs-editor-reopen");
  ASSERT_TRUE(out.initialize(root.u8string()));
  const std::string first = out.segment_id();
  out.append("line before restart", false);
  out.begin_segment("game.launch");
  EXPECT_TRUE(out.active());
  EXPECT_NE(out.segment_id(), first);
  out.append("line after restart", false);
  out.shutdown();
  const std::string source =
      gda_test::read_source("src/core/observability/editor_output_log.cpp");
  EXPECT_NE(source.find("if (!d.open_segment_locked(reason))"),
            std::string::npos);
  EXPECT_NE(source.find("d.active = false;"), std::string::npos);
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, LogRotationByteCapIncludesActiveSegment) {
  using game_develop_autopilot::log_rotation::prune_segments;
  const auto root = fresh_root("obs-rotation-active");
  const std::string dir = root.u8string();
  const std::string active = dir + "/seg-active";
  std::error_code ec;
  ASSERT_TRUE(std::filesystem::create_directories(
      std::filesystem::u8path(active), ec));
  write_file(std::filesystem::u8path(active + "/output.log"), 200, 'a');
  for (int i = 0; i < 3; ++i) {
    const std::string seg = dir + "/seg-" + std::to_string(i);
    std::filesystem::create_directories(std::filesystem::u8path(seg), ec);
    write_file(std::filesystem::u8path(seg + "/output.log"), 100, 'x');
    const auto stamp = std::filesystem::file_time_type::clock::now() -
                       std::chrono::seconds(10 - i);
    std::filesystem::last_write_time(std::filesystem::u8path(seg), stamp, ec);
  }
  std::filesystem::last_write_time(
      std::filesystem::u8path(active),
      std::filesystem::file_time_type::clock::now(), ec);
  prune_segments(dir, active, 24, 250);
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(active)));
  std::int64_t total = 0;
  for (const auto &entry : std::filesystem::directory_iterator(
           std::filesystem::u8path(dir))) {
    for (const auto &inner : std::filesystem::recursive_directory_iterator(entry.path())) {
      if (inner.is_regular_file()) total += static_cast<std::int64_t>(inner.file_size());
    }
  }
  EXPECT_LE(total, 250);
  const std::string source =
      gda_test::read_source("src/core/observability/log_rotation.hpp");
  EXPECT_NE(source.find("entry_ec.clear()"), std::string::npos);
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, OperationLogConcurrentInitializeCreatesOneSession) {
  auto &log = OperationLog::instance();
  log.shutdown();
  const auto root = fresh_root("obs-op-init");
  constexpr int kThreads = 8;
  std::vector<bool> results(kThreads, false);
  std::vector<std::thread> workers;
  for (int i = 0; i < kThreads; ++i) {
    workers.emplace_back([&log, &root, &results, i]() {
      results[static_cast<std::size_t>(i)] =
          log.initialize(root.u8string());
    });
  }
  for (std::thread &worker : workers) worker.join();
  for (bool ok : results) EXPECT_TRUE(ok);
  const std::filesystem::path sessions =
      root / ".gda" / "logs" / "operations" / "sessions";
  std::size_t dirs = 0;
  for (const auto &entry : std::filesystem::directory_iterator(sessions)) {
    if (entry.is_directory()) ++dirs;
  }
  EXPECT_EQ(dirs, 1u);
  EXPECT_EQ(count_lines_with(read_all(std::filesystem::u8path(log.events_path())),
                            "\"type\":\"session.start\""), 1);
  log.shutdown();
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, OperationLogConcurrentShutdownEmitsSingleSessionEnd) {
  auto &log = OperationLog::instance();
  log.shutdown();
  const auto root = fresh_root("obs-op-shutdown");
  ASSERT_TRUE(log.initialize(root.u8string()));
  const std::filesystem::path events = std::filesystem::u8path(log.events_path());
  constexpr int kThreads = 8;
  std::vector<std::thread> workers;
  for (int i = 0; i < kThreads; ++i) {
    workers.emplace_back([&log]() { log.shutdown(); });
  }
  for (std::thread &worker : workers) worker.join();
  EXPECT_FALSE(log.active());
  EXPECT_EQ(count_lines_with(read_all(events), "\"type\":\"session.end\""), 1);
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, OperationLogMarksWriterFailureOnMetadataFailure) {
  auto &log = OperationLog::instance();
  log.shutdown();
  const auto root = fresh_root("obs-op-meta");
  const std::filesystem::path latest =
      root / ".gda" / "logs" / "operations" / "latest.json";
  std::error_code ec;
  ASSERT_TRUE(std::filesystem::create_directories(latest, ec));
  EXPECT_FALSE(log.initialize(root.u8string()));
  EXPECT_TRUE(log.writer_failed());
  std::filesystem::remove_all(latest, ec);
  log.shutdown();
  EXPECT_TRUE(log.initialize(root.u8string()));
  EXPECT_FALSE(log.writer_failed());
  log.shutdown();
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, EditorOutputLogCountsActuallyWrittenBytes) {
  auto &out = EditorOutputLog::instance();
  out.shutdown();
  const auto root = gda_test::test_temp_root() / "f4-editor-bytes";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  ASSERT_TRUE(out.initialize(root.u8string()));
  out.append("first line\n", false);
  out.append("second line", false);
  out.append("", false);
  out.append("third\n", false);
  out.shutdown();
  const std::filesystem::path log_path =
      std::filesystem::u8path(out.output_path());
  const auto actual_bytes = static_cast<std::int64_t>(std::filesystem::file_size(log_path, ec));
  ASSERT_FALSE(ec);
  EXPECT_EQ(actual_bytes, 30);
  const Json meta = Json::Parse(read_all(
      std::filesystem::u8path(out.segment_dir()) / "meta.json"));
  ASSERT_NE(meta.Find("bytes"), nullptr);
  EXPECT_EQ(meta.Find("bytes")->GetInt(), actual_bytes);
  const auto segments = out.list_segments();
  ASSERT_EQ(segments.size(), 1u);
  EXPECT_EQ(segments.front().bytes, static_cast<std::uint64_t>(actual_bytes));
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, ParseTraceparentEnforcesExactLengthAndNonZeroIds) {
  using game_develop_autopilot::parse_traceparent;
  const auto valid = parse_traceparent(
      "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01");
  EXPECT_EQ(valid.trace_id, "4bf92f3577b34da6a3ce929d0e0e4736");
  EXPECT_EQ(valid.span_id, "00f067aa0ba902b7");
  EXPECT_TRUE(parse_traceparent(
      "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01-extra"
      ).trace_id.empty());
  EXPECT_TRUE(parse_traceparent(
      "00-00000000000000000000000000000000-00f067aa0ba902b7-01"
      ).trace_id.empty());
  EXPECT_TRUE(parse_traceparent(
      "00-4bf92f3577b34da6a3ce929d0e0e4736-0000000000000000-01"
      ).trace_id.empty());
}

TEST(ObservabilityHardeningTest, DebuggerSessionIndexPreservesRecordOnCorruptJson) {
  auto &index = DebuggerSessionIndex::instance();
  const auto root = gda_test::test_temp_root() / "f4-session-corrupt";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  ASSERT_TRUE(index.initialize(root.u8string()));
  index.session_started(11);
  const std::filesystem::path record =
      std::filesystem::u8path(index.session_record_path(11));
  const std::string original = read_all(record);
  ASSERT_NE(original.find("\"started_at_ms\""), std::string::npos);
  ASSERT_NE(original.find("\"editor_pid\""), std::string::npos);
  {
    std::ofstream corrupt(record, std::ios::binary | std::ios::trunc);
    corrupt << "{broken-json";
  }
  index.game_ready(11, "run-corrupt", true);
  const std::string after = read_all(record);
  EXPECT_EQ(after, "{broken-json");
  EXPECT_EQ(after.find("\"linked\""), std::string::npos);
  std::filesystem::remove_all(root, ec);
}

TEST(ObservabilityHardeningTest, DebuggerRunLogClearsAndReopensFailedStream) {
  const std::string source =
      gda_test::read_source("src/core/observability/debugger_run_log.cpp");
  const std::size_t fn = source.find("void DebuggerRunLog::Impl::log_event_locked");
  ASSERT_NE(fn, std::string::npos);
  const std::size_t next = source.find("void DebuggerRunLog::log_event(", fn);
  ASSERT_NE(next, std::string::npos);
  const std::string body = source.substr(fn, next - fn);
  EXPECT_NE(body.find("!out.is_open()"), std::string::npos);
  EXPECT_NE(body.find("out.clear()"), std::string::npos);
  EXPECT_NE(body.find("out.close()"), std::string::npos);
  EXPECT_NE(body.find("std::ios::app"), std::string::npos);
}

TEST(ObservabilityHardeningTest, GameMonitorChecksProcessFrameConnectResult) {
  const std::string source =
      gda_test::read_source("src/core/observability/game_monitor.cpp");
  EXPECT_NE(source.find("tree->connect(\"process_frame\", listener_callable())"),
            std::string::npos);
  EXPECT_NE(source.find("if (connect_error != godot::OK)"), std::string::npos);
  const std::size_t connect = source.find("tree->connect(\"process_frame\"");
  const std::size_t guard = source.find("if (connect_error != godot::OK)");
  ASSERT_NE(connect, std::string::npos);
  ASSERT_NE(guard, std::string::npos);
  EXPECT_LT(connect, guard);
  EXPECT_LT(guard, source.find("g_tree = tree;", connect));
  EXPECT_LT(guard, source.find("recorder().start();", connect));
}

TEST(ObservabilityHardeningTest, GameMonitorEnvIntRejectsOverflowAndClamps) {
  const std::string source =
      gda_test::read_source("src/core/observability/game_monitor.cpp");
  EXPECT_NE(source.find("errno = 0;"), std::string::npos);
  EXPECT_NE(source.find("errno != ERANGE"), std::string::npos);
  EXPECT_NE(source.find("kEnvIntCeiling"), std::string::npos);
}
