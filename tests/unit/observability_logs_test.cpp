#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "core/command_queue.hpp"
#include "core/control/control_service.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "core/control/gcp_invocation_sink.hpp"
#include "core/observability/debugger_run_log.hpp"
#include "core/observability/editor_output_log.hpp"
#include "core/observability/log_rotation.hpp"
#include "core/observability/operation_log.hpp"
#include "core/observability/sanitize_policy.hpp"
#include "core/transport/ipc_waiters.hpp"
#include "support/gcp_dispatcher_fixture.hpp"
#include "support/test_temp.hpp"
#include "util/json_value.hpp"

namespace {

using game_develop_autopilot::DebuggerRunLog;
using game_develop_autopilot::DebuggerSessionIndex;
using game_develop_autopilot::EditorOutputLog;
using game_develop_autopilot::OperationCategory;
using game_develop_autopilot::LogSeverity;
using game_develop_autopilot::OperationContext;
using game_develop_autopilot::OperationEvent;
using game_develop_autopilot::OperationFilter;
using game_develop_autopilot::OperationLog;
using game_develop_autopilot::ScopedOperationContext;
using Json = game_develop_autopilot::util::JsonValue;
using gda::control::ControlService;
using gda::control::GcpDispatcher;

std::string read_file(const std::string &path) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::vector<Json> read_jsonl(const std::string &path) {
  std::vector<Json> out;
  const std::string text = read_file(path);
  std::size_t start = 0;
  while (start < text.size()) {
    const std::size_t end = text.find('\n', start);
    const std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (!line.empty()) out.push_back(Json::Parse(line));
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return out;
}

class ObservabilityLogsTest : public ::testing::Test {
protected:
  void SetUp() override {
    OperationLog::instance().shutdown();
    EditorOutputLog::instance().shutdown();
    DebuggerRunLog::instance().shutdown();
    game_develop_autopilot::sanitize_policy::set_enabled(true);
    static std::atomic<int> counter{0};
    root_ = gda_test::test_temp_root() /
            ("observability-logs-" + std::to_string(++counter) + "-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" +
             std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())));
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
    std::filesystem::create_directories(root_, ec);
  }

  void TearDown() override {
    OperationLog::instance().shutdown();
    EditorOutputLog::instance().shutdown();
    DebuggerRunLog::instance().shutdown();
    game_develop_autopilot::sanitize_policy::set_enabled(true);
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
  }

  std::filesystem::path root_;
};

TEST_F(ObservabilityLogsTest, PluginOperationSessionLayoutAndMetadata) {
  OperationLog &log = OperationLog::instance();
  ASSERT_TRUE(log.initialize(root_.string()));
  EXPECT_TRUE(log.persistent());
  EXPECT_EQ(log.log_root(), (root_ / ".gda" / "logs" / "operations").generic_string());
  log.log_typed(LogSeverity::Info, OperationCategory::Operation, "operation.received", "control", "received", Json(Json::object_tag));
  ASSERT_TRUE(log.flush());
  const std::string session = log.session_id();
  ASSERT_NE(log.events_path().find("/.gda/logs/operations/sessions/" + session + "/"), std::string::npos);
  const Json latest = Json::Parse(read_file(log.log_root() + "/latest.json"));
  EXPECT_EQ(latest.Find("session_id")->GetString(), session);
  log.shutdown();
  const Json meta = Json::Parse(read_file(log.session_dir() + "/meta.json"));
  EXPECT_EQ(meta.Find("complete")->GetBool(), true);
  EXPECT_EQ(meta.Find("kind")->GetString(), "gda.operation.plugin");
  const auto lines = read_jsonl(log.events_path());
  ASSERT_GE(lines.size(), 3u);
  EXPECT_EQ(lines.front().Find("type")->GetString(), "session.start");
  EXPECT_EQ(lines.back().Find("type")->GetString(), "session.end");
  for (const Json &line : lines) {
    EXPECT_EQ(line.Find("kind")->GetString(), "gda.operation.plugin");
    EXPECT_EQ(line.Find("session_id")->GetString(), session);
    EXPECT_TRUE(line.Find("data")->IsObject());
  }
}

TEST_F(ObservabilityLogsTest, OperationQueriesRedactionAndCliContext) {
  OperationLog &log = OperationLog::instance();
  ASSERT_TRUE(log.initialize(root_.string()));
  {
    ScopedOperationContext scope(OperationContext{"req-ctx", "task-ctx", "trace-ctx", "span-ctx", "cli-run-ctx", "/tmp/cli-project"});
    Json data(Json::object_tag);
    data["token"] = "super-secret-token";
    data["target"] = "res://scene.tscn";
    log.log_typed(LogSeverity::Error, OperationCategory::Operation, "operation.failed", "control", "failed", std::move(data));
  }
  OperationFilter filter;
  filter.request_id = "REQ-CTX";
  const auto found = log.query(filter);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_EQ(found.front().task_id, "task-ctx");
  EXPECT_EQ(found.front().cli_run_id, "cli-run-ctx");
  EXPECT_EQ(found.front().cli_project, "/tmp/cli-project");
  const std::string text = read_file(log.events_path());
  EXPECT_EQ(text.find("super-secret-token"), std::string::npos);
  EXPECT_NE(text.find("<REDACTED>"), std::string::npos);
  EXPECT_NE(text.find("res://scene.tscn"), std::string::npos);
  const auto counts = log.severity_counts();
  EXPECT_EQ(counts[3], 1u);
  log.clear_memory();
  EXPECT_TRUE(log.query_recent().empty());
  EXPECT_NE(read_file(log.events_path()).find("operation.failed"), std::string::npos);
}

TEST_F(ObservabilityLogsTest, EditorOutputSegmentsSurviveGameLaunchAndRestart) {
  EditorOutputLog &out = EditorOutputLog::instance();
  ASSERT_TRUE(out.initialize(root_.string()));
  const std::string first_segment = out.segment_id();
  out.append("editor startup line", false);
  out.append("editor startup error", true);
  out.begin_segment("game.launch");
  const std::string second_segment = out.segment_id();
  EXPECT_NE(first_segment, second_segment);
  out.append("after launching game", false);
  EXPECT_NE(out.read_segment(first_segment).find("editor startup line"), std::string::npos);
  EXPECT_NE(out.read_segment(first_segment).find("editor startup error"), std::string::npos);
  EXPECT_NE(out.read_segment(second_segment).find("after launching game"), std::string::npos);
  EXPECT_EQ(out.read_segment(first_segment).find("after launching game"), std::string::npos);
  out.shutdown();
  const Json first_meta = Json::Parse(read_file(out.log_root() + "/segments/" + first_segment + "/meta.json"));
  EXPECT_EQ(first_meta.Find("complete")->GetBool(), true);
  EXPECT_EQ(first_meta.Find("end_reason")->GetString(), "game.launch");
  ASSERT_TRUE(out.initialize(root_.string()));
  const std::string third_segment = out.segment_id();
  EXPECT_NE(third_segment, second_segment);
  out.append("after editor restart", false);
  EXPECT_NE(out.read_segment(second_segment).find("after launching game"), std::string::npos);
  EXPECT_EQ(out.list_segments().size(), 3u);
}

TEST_F(ObservabilityLogsTest, DebuggerRunsSeparateAndEditorSessionLinks) {
  DebuggerRunLog &run = DebuggerRunLog::instance();
  ASSERT_TRUE(run.initialize(root_.string()));
  const std::string first_run = run.run_id();
  Json ready(Json::object_tag);
  ready["scene_ready"] = true;
  run.log_event("info", "game.ready", "game bridge ready", ready);
  run.log_message(false, "hello from game");
  Json err(Json::object_tag);
  err["file"] = "res://main.gd";
  err["function"] = "_ready";
  err["line"] = 12;
  err["code"] = "boom";
  err["rationale"] = "script failed";
  err["warning"] = false;
  run.log_error("script failed", err, false);
  ASSERT_TRUE(run.flush());
  ASSERT_NE(run.events_path().find("/.gda/logs/debugger/runs/" + first_run + "/"), std::string::npos);
  run.shutdown();
  const auto events = read_jsonl(run.events_path());
  bool found_ready = false, found_stdout = false, found_error = false;
  for (const Json &event : events) {
    const std::string type = event.Find("type")->GetString();
    if (type == "game.ready") found_ready = true;
    if (type == "console.message") {
      found_stdout = true;
      EXPECT_EQ(event.Find("message")->GetString(), "hello from game");
      EXPECT_EQ(event.Find("data")->Find("stream")->GetString(), "stdout");
    }
    if (type == "debugger.error") {
      found_error = true;
      EXPECT_EQ(event.Find("severity")->GetString(), "error");
      EXPECT_EQ(event.Find("data")->Find("line")->GetInt(), 12);
    }
  }
  EXPECT_TRUE(found_ready);
  EXPECT_TRUE(found_stdout);
  EXPECT_TRUE(found_error);
  const Json first_meta = Json::Parse(read_file(run.run_dir() + "/meta.json"));
  EXPECT_EQ(first_meta.Find("complete")->GetBool(), true);
  EXPECT_EQ(first_meta.Find("kind")->GetString(), "gda.debugger.run");
  ASSERT_TRUE(run.initialize(root_.string()));
  const std::string second_run = run.run_id();
  EXPECT_NE(first_run, second_run);
  run.log_message(false, "second run output");
  run.shutdown();
  EXPECT_NE(read_file(root_.string() + "/.gda/logs/debugger/runs/" + first_run + "/events.jsonl").find("hello from game"), std::string::npos);
  EXPECT_NE(read_file(root_.string() + "/.gda/logs/debugger/runs/" + second_run + "/events.jsonl").find("second run output"), std::string::npos);
  DebuggerSessionIndex &index = DebuggerSessionIndex::instance();
  ASSERT_TRUE(index.initialize(root_.string()));
  index.session_started(7);
  index.game_ready(7, first_run, true);
  const std::string record_path = index.session_record_path(7);
  ASSERT_FALSE(record_path.empty());
  const Json record = Json::Parse(read_file(record_path));
  EXPECT_EQ(record.Find("status")->GetString(), "linked");
  EXPECT_EQ(record.Find("game_run_id")->GetString(), first_run);
  EXPECT_EQ(record.Find("debugger_session_id")->GetInt(), 7);
}

TEST_F(ObservabilityLogsTest, ThreeLogRootsAreSeparate) {
  ASSERT_TRUE(OperationLog::instance().initialize(root_.string()));
  ASSERT_TRUE(EditorOutputLog::instance().initialize(root_.string()));
  ASSERT_TRUE(DebuggerRunLog::instance().initialize(root_.string()));
  OperationLog::instance().log_typed(LogSeverity::Info, OperationCategory::Operation, "operation.step", "composition", "step", Json(Json::object_tag));
  EditorOutputLog::instance().append("console line", false);
  DebuggerRunLog::instance().log_message(false, "game line");
  const std::string base = (root_ / ".gda" / "logs").generic_string();
  EXPECT_EQ(OperationLog::instance().events_path().rfind(base + "/operations/", 0), 0u);
  EXPECT_EQ(EditorOutputLog::instance().output_path().rfind(base + "/editor-output/", 0), 0u);
  EXPECT_EQ(DebuggerRunLog::instance().events_path().rfind(base + "/debugger/", 0), 0u);
  EXPECT_EQ(read_file(OperationLog::instance().events_path()).find("console line"), std::string::npos);
  EXPECT_EQ(read_file(EditorOutputLog::instance().output_path()).find("operation.step"), std::string::npos);
  EXPECT_EQ(read_file(DebuggerRunLog::instance().events_path()).find("console line"), std::string::npos);
}

TEST_F(ObservabilityLogsTest, RequestPipelineRecordsAcceptedStartedFinishedAndCliFields) {
  using namespace game_develop_autopilot;
  CommandQueue queue;
  queue.drain();
  auto execute = [](const util::JsonValue &) {
    return util::JsonValue(util::JsonValue::Object{{"ok", true}, {"value", "done"}});
  };
  ControlService service;
  std::atomic<int> releases{0};
  IpcWaiterSet workers;
  workers.open();
  OperationLog &log = OperationLog::instance();
  ASSERT_TRUE(log.initialize(root_.string()));
  GcpInvocationSink sink(execute, &workers, &queue, &service.jobs(), [&] { ++releases; }, "inst-1");
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string program = R"({"steps":[{"verb":"get","ref":{"dimension":"scene","value":"."},"member":{"kind":"property","name":"name"}}]})";
  Json request(Json::object_tag);
  request["v"] = 1;
  request["kind"] = "request";
  request["id"] = "req-pipeline";
  request["instance_id"] = "inst-1";
  request["method"] = "program.run";
  Json params(Json::array_tag);
  Json param(Json::object_tag);
  param["key"] = "program";
  param["value"] = program;
  params.PushBack(std::move(param));
  request["params"] = std::move(params);
  Json trace(Json::object_tag);
  trace["traceparent"] = "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01";
  request["trace"] = std::move(trace);
  request["deadline_ms"] = 30000;
  Json client(Json::object_tag);
  client["run_id"] = "cli-run-1";
  client["project"] = "/tmp/cli-owner";
  request["client"] = std::move(client);
  const auto started = dispatcher.handle_frame(9, request.Dump());
  EXPECT_EQ(started.status, gda::gcp::Status::pending);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (queue.stats().pending == 0 && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
  queue.drain();
  workers.join();
  EXPECT_EQ(releases.load(), 1);
  const auto events = log.query_recent();
  bool received = false, accepted = false, started_event = false, finished = false;
  std::string task_id;
  for (const OperationEvent &event : events) {
    if (event.request_id != "req-pipeline") continue;
    EXPECT_EQ(event.cli_run_id, "cli-run-1");
    EXPECT_EQ(event.cli_project, "/tmp/cli-owner");
    if (event.type == "operation.received") received = true;
    if (event.type == "operation.accepted") { accepted = true; task_id = event.task_id; }
    if (event.type == "operation.started") { started_event = true; EXPECT_EQ(event.task_id, task_id); }
    if (event.type == "operation.finished") { finished = true; EXPECT_EQ(event.task_id, task_id); EXPECT_TRUE(event.duration_ms.has_value()); }
  }
  EXPECT_TRUE(received);
  EXPECT_TRUE(accepted);
  EXPECT_TRUE(started_event);
  EXPECT_TRUE(finished);
  EXPECT_FALSE(task_id.empty());
}


TEST_F(ObservabilityLogsTest, EditorOutputSegmentMetaIncludesUnifiedSource) {
  EditorOutputLog &out = EditorOutputLog::instance();
  ASSERT_TRUE(out.initialize(root_.string()));
  out.append("line", false);
  out.shutdown();
  const Json meta = Json::Parse(read_file(out.segment_dir() + "/meta.json"));
  EXPECT_EQ(meta.Find("source")->GetString(), "editor_output");
  EXPECT_EQ(meta.Find("kind")->GetString(), "gda.editor_output.segment");
  EXPECT_EQ(meta.Find("complete")->GetBool(), true);
}

TEST_F(ObservabilityLogsTest, DebuggerEventsCarryGameRunId) {
  DebuggerRunLog &run = DebuggerRunLog::instance();
  ASSERT_TRUE(run.initialize(root_.string()));
  run.log_message(false, "line");
  run.shutdown();
  const auto events = read_jsonl(run.events_path());
  ASSERT_GE(events.size(), 3u);
  for (const Json &event : events) {
    ASSERT_NE(event.Find("game_run_id"), nullptr);
    EXPECT_EQ(event.Find("game_run_id")->GetString(), run.run_id());
  }
}

TEST_F(ObservabilityLogsTest, LogRotationPrunesOldestSegmentsAndKeepsActive) {
  using game_develop_autopilot::log_rotation::kMaxBytes;
  using game_develop_autopilot::log_rotation::kMaxFiles;
  using game_develop_autopilot::log_rotation::prune_segments;
  EXPECT_EQ(kMaxFiles, 24);
  EXPECT_EQ(kMaxBytes, 2LL * 1024LL * 1024LL * 1024LL);
  const std::string root = (root_ / ".gda" / "logs" / "editor-output" / "segments").generic_string();
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::u8path(root), ec);
  const std::string active = root + "/seg-30-active";
  for (int i = 0; i < 30; ++i) {
    const std::string dir = root + "/seg-" + std::to_string(i);
    std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
    std::ofstream out(std::filesystem::u8path(dir + "/output.log"), std::ios::binary);
    out << "line " << i << "\n";
    out.close();
    const auto stamp = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(30 - i);
    std::filesystem::last_write_time(std::filesystem::u8path(dir), stamp, ec);
  }
  std::filesystem::create_directories(std::filesystem::u8path(active), ec);
  {
    std::ofstream out(std::filesystem::u8path(active + "/output.log"), std::ios::binary);
    out << "active\n";
  }
  const auto latest = std::filesystem::file_time_type::clock::now();
  std::filesystem::last_write_time(std::filesystem::u8path(active), latest, ec);
  prune_segments(root, active);
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(active)));
  EXPECT_FALSE(std::filesystem::exists(std::filesystem::u8path(root + "/seg-0")));
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(root + "/seg-29")));
  std::size_t count = 0;
  for (const auto &entry : std::filesystem::directory_iterator(std::filesystem::u8path(root))) {
    (void)entry;
    ++count;
  }
  EXPECT_EQ(count, 24u);
}

TEST_F(ObservabilityLogsTest, LogRotationPrunesByByteLimitAndKeepsActive) {
  using game_develop_autopilot::log_rotation::prune_segments;
  const std::string root = (root_ / "byte-rotation").generic_string();
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::u8path(root), ec);
  const std::string active = root + "/seg-active";
  for (int i = 0; i < 6; ++i) {
    const std::string dir = root + "/seg-" + std::to_string(i);
    std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
    std::ofstream out(std::filesystem::u8path(dir + "/output.log"), std::ios::binary);
    out << std::string(100, 'x');
    out.close();
    const auto stamp = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(10 - i);
    std::filesystem::last_write_time(std::filesystem::u8path(dir), stamp, ec);
  }
  std::filesystem::create_directories(std::filesystem::u8path(active), ec);
  {
    std::ofstream out(std::filesystem::u8path(active + "/output.log"), std::ios::binary);
    out << "active";
  }
  const auto latest = std::filesystem::file_time_type::clock::now();
  std::filesystem::last_write_time(std::filesystem::u8path(active), latest, ec);
  prune_segments(root, active, 24, 250);
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(active)));
  for (int i = 0; i < 4; ++i) {
    EXPECT_FALSE(std::filesystem::exists(std::filesystem::u8path(root + "/seg-" + std::to_string(i))));
  }
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(root + "/seg-4")));
  EXPECT_TRUE(std::filesystem::exists(std::filesystem::u8path(root + "/seg-5")));
}
} // namespace
