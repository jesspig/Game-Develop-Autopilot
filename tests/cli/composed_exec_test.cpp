#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "app/commands/composed_exec.hpp"
#include "app/commands/helpers.hpp"
#include "app/native.hpp"
#include "app/test_command.hpp"
#include "spec/composed_tokens.hpp"
#include "model/json_parse.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/gcp/request.hpp"
#include "services/session/session.hpp"
#include "services/target/probe.hpp"
#include "spec/parse_options.hpp"

TEST(ComposedExec, ProgramPreviewRecordsValidatedSteps) {
  using namespace gda::cli;
  app::CommandContext context;
  app::Program program;
  program.command = "batch";
  const auto confirmed = spec::parse_composed(
      {"set", "--scene", ".", "--property", "visible", "--value", "true", "--confirm", "--as", "w"});
  ASSERT_TRUE(confirmed.ok) << confirmed.error;
  ASSERT_EQ(program.append(context, confirmed.plan), 0);
  ASSERT_EQ(program.preview.size(), 1u);
  const auto& item = program.preview[0];
  EXPECT_EQ(item.find("verb")->as_string(), "set");
  EXPECT_TRUE(item.find("confirm")->as_boolean());
  EXPECT_TRUE(item.find("requires_confirm")->as_boolean());
  EXPECT_EQ(item.find("as")->as_string(), "w");
  EXPECT_EQ(item.find("ref")->find("dimension")->as_string(), "scene");
  EXPECT_EQ(item.find("member")->find("kind")->as_string(), "property");
  const auto unconfirmed =
      spec::parse_composed({"set", "--scene", ".", "--property", "visible", "--value", "true"});
  ASSERT_TRUE(unconfirmed.ok) << unconfirmed.error;
  EXPECT_EQ(program.append(context, unconfirmed.plan), 4);
  EXPECT_EQ(program.preview.size(), 1u);
  EXPECT_EQ(program.count, 1u);
}

TEST(ComposedExec, PendingTaskRefExtractedFromRunningResult) {
  gda::cli::model::JsonValue result = gda::cli::model::JsonValue::object();
  result.set("task_id", gda::cli::model::JsonValue::string("task-7"));
  result.set("state", gda::cli::model::JsonValue::string("running"));
  result.set("generation", gda::cli::model::JsonValue::number(3));
  gda::cli::app::PendingTask pending;
  ASSERT_TRUE(gda::cli::app::pending_task_from_result(result, pending));
  EXPECT_EQ(pending.task_id, "task-7");
  EXPECT_EQ(pending.generation, 3);
}

TEST(ComposedExec, NonRunningResultHasNoPendingTask) {
  gda::cli::model::JsonValue done = gda::cli::model::JsonValue::object();
  done.set("task_id", gda::cli::model::JsonValue::string("task-7"));
  done.set("state", gda::cli::model::JsonValue::string("succeeded"));
  gda::cli::app::PendingTask pending;
  EXPECT_FALSE(gda::cli::app::pending_task_from_result(done, pending));
  gda::cli::model::JsonValue bare = gda::cli::model::JsonValue::object();
  bare.set("state", gda::cli::model::JsonValue::string("running"));
  EXPECT_FALSE(gda::cli::app::pending_task_from_result(bare, pending));
}

TEST(ComposedExec, TerminalTaskStates) {
  EXPECT_TRUE(gda::cli::app::task_state_is_terminal("succeeded"));
  EXPECT_TRUE(gda::cli::app::task_state_is_terminal("failed"));
  EXPECT_TRUE(gda::cli::app::task_state_is_terminal("cancelled"));
  EXPECT_FALSE(gda::cli::app::task_state_is_terminal("running"));
  EXPECT_FALSE(gda::cli::app::task_state_is_terminal("pending"));
  EXPECT_FALSE(gda::cli::app::task_state_is_terminal("blocked"));
  EXPECT_FALSE(gda::cli::app::task_state_is_terminal("cancelling"));
}

TEST(ComposedExec, PollOutcomeSucceededUnwrapsTaskResult) {
  gda::cli::model::JsonValue poll = gda::cli::model::JsonValue::object();
  poll.set("task_id", gda::cli::model::JsonValue::string("task-7"));
  poll.set("state", gda::cli::model::JsonValue::string("succeeded"));
  poll.set("result", gda::cli::model::JsonValue::string("{\"value\":42}"));
  std::string state;
  std::string error;
  gda::cli::model::JsonValue payload;
  ASSERT_TRUE(gda::cli::app::task_poll_outcome(poll, state, payload, error));
  EXPECT_EQ(state, "succeeded");
  ASSERT_NE(payload.find("value"), nullptr);
  EXPECT_EQ(payload.find("value")->as_number(), 42);
  const gda::cli::model::JsonValue* task_id = payload.find("task_id");
  ASSERT_NE(task_id, nullptr);
  EXPECT_EQ(task_id->as_string(), "task-7");
}

TEST(ComposedExec, PollOutcomeFailedExtractsMessage) {
  gda::cli::model::JsonValue poll = gda::cli::model::JsonValue::object();
  poll.set("task_id", gda::cli::model::JsonValue::string("task-9"));
  poll.set("state", gda::cli::model::JsonValue::string("failed"));
  poll.set("error_message",
           gda::cli::model::JsonValue::string("{\"message\":\"boom\",\"code\":\"internal_error\"}"));
  std::string state;
  std::string error;
  gda::cli::model::JsonValue payload;
  EXPECT_FALSE(gda::cli::app::task_poll_outcome(poll, state, payload, error));
  EXPECT_EQ(state, "failed");
  EXPECT_EQ(error, "boom");
}

TEST(ComposedExec, AwaitPendingTaskPollsUntilTerminal) {
  int calls = 0;
  const auto fetch = [&calls]() {
    ++calls;
    gda::cli::model::JsonValue poll = gda::cli::model::JsonValue::object();
    poll.set("task_id", gda::cli::model::JsonValue::string("task-7"));
    poll.set("state",
           gda::cli::model::JsonValue::string(calls < 3 ? "running" : "succeeded"));
    poll.set("result", gda::cli::model::JsonValue::string("{\"value\":1}"));
    gda::cli::app::NativeCall call;
    call.ok = true;
    call.result = poll;
    return call;
  };
  const gda::cli::app::TaskWaitResult outcome = gda::cli::app::await_pending_task(fetch, 5000, 1);
  EXPECT_TRUE(outcome.terminal);
  EXPECT_TRUE(outcome.succeeded);
  EXPECT_EQ(calls, 3);
}

TEST(ComposedExec, AwaitPendingTaskTimesOutWithoutTerminal) {
  const auto fetch = []() {
    gda::cli::model::JsonValue poll = gda::cli::model::JsonValue::object();
    poll.set("task_id", gda::cli::model::JsonValue::string("task-7"));
    poll.set("state", gda::cli::model::JsonValue::string("running"));
    gda::cli::app::NativeCall call;
    call.ok = true;
    call.result = poll;
    return call;
  };
  const gda::cli::app::TaskWaitResult outcome = gda::cli::app::await_pending_task(fetch, 30, 1);
  EXPECT_FALSE(outcome.terminal);
}

TEST(ComposedExec, TaskPreservesWideIntegerResults) {
  using gda::cli::model::JsonValue;
  auto poll = JsonValue::object();
  poll.set("state", JsonValue::string("succeeded"));
  const std::string result = R"({"value":[9223372036854775807,-9223372036854775808,18446744073709551615]})";
  poll.set("result", JsonValue::string(result));
  std::string state, error;
  JsonValue payload;
  ASSERT_TRUE(gda::cli::app::task_poll_outcome(poll, state, payload, error));
  EXPECT_EQ(payload.dump_compact(), result);
}

TEST(ComposedExec, WaitBudgetFromOptions) {
  gda::cli::spec::OptionsView waited;
  gda::cli::spec::OptionValue wait_value;
  wait_value.name = "wait";
  wait_value.type = gda::cli::spec::FlagType::kString;
  wait_value.text = "5";
  waited.add_keyed("waitText", wait_value);
  EXPECT_EQ(gda::cli::app::wait_timeout_millis(waited), 5000);
  gda::cli::spec::OptionsView untouched;
  EXPECT_EQ(gda::cli::app::wait_timeout_millis(untouched), 30000);
}

namespace {

struct ExecFakeBus {
  std::vector<std::string> templates;
  std::vector<std::string> writes;
  std::size_t next = 0;
};

std::string fake_request_id_from(const std::string& frame) {
  const std::string key = "\"id\":\"";
  const std::size_t begin = frame.find(key);
  if (begin == std::string::npos) return std::string();
  const std::size_t start = begin + key.size();
  const std::size_t end = frame.find('"', start);
  if (end == std::string::npos) return std::string();
  return frame.substr(start, end - start);
}

class ExecFakeChannel : public gda::cli::services::session::Channel {
 public:
  ExecFakeChannel(ExecFakeBus* bus, std::string response_template)
      : bus_(bus), template_(std::move(response_template)) {
    script_.push_back(gda::cli::services::session::encode_frame(
        "{\"v\":1,\"kind\":\"auth_response\",\"id\":\"auth-1\",\"status\":\"ok\",\"error\":0,\"error_message\":\"\"}"));
  }
  bool write_all(std::string_view bytes, std::string& error) override {
    error.clear();
    const std::string text(bytes);
    bus_->writes.push_back(text);
    if (text.find("\"kind\":\"request\"") == std::string::npos) return true;
    std::string response = template_;
    const std::string id = fake_request_id_from(text);
    const std::size_t placeholder = response.find("{id}");
    if (placeholder != std::string::npos) response.replace(placeholder, 4, id);
    script_.push_back(gda::cli::services::session::encode_frame(response));
    return true;
  }
  bool read_some(std::string& out, int, bool& closed, std::string& error) override {
    error.clear();
    closed = false;
    if (script_.empty()) { out.clear(); return true; }
    out = script_.front();
    script_.erase(script_.begin());
    return true;
  }
  void close() override {}
 private:
  ExecFakeBus* bus_;
  std::string template_;
  std::vector<std::string> script_;
};

std::string pending_template() {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"pending","params":[{"key":"result","value":"{\"task_id\":\"task-1\",\"instance_id\":\"p1\",\"generation\":3,\"state\":\"running\"}"}]})";
}

std::string task_running_template() {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"ok","params":[{"key":"result","value":"{\"task_id\":\"task-1\",\"instance_id\":\"p1\",\"generation\":3,\"state\":\"running\",\"progress\":0,\"progress_message\":\"\",\"result\":\"\",\"error\":0,\"error_symbol\":\"none\",\"error_message\":\"\",\"cancel_stage\":\"none\"}"}]})";
}

std::string task_succeeded_template() {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"ok","params":[{"key":"result","value":"{\"task_id\":\"task-1\",\"instance_id\":\"p1\",\"generation\":3,\"state\":\"succeeded\",\"progress\":0,\"progress_message\":\"\",\"result\":\"{\\\"result\\\":42}\",\"error\":0,\"error_symbol\":\"none\",\"error_message\":\"\",\"cancel_stage\":\"none\"}"}]})";
}

std::string task_failed_with_error_template(int error) {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"ok","params":[{"key":"result","value":"{\"task_id\":\"task-1\",\"instance_id\":\"p1\",\"generation\":3,\"state\":\"failed\",\"progress\":0,\"progress_message\":\"\",\"result\":\"\",\"error\":)" +
         std::to_string(error) +
         R"(,\"error_symbol\":\"unknown\",\"error_message\":\"{\\\"message\\\":\\\"boom\\\"}\",\"cancel_stage\":\"none\"}"}]})";
}

std::string task_failed_template() {
  return task_failed_with_error_template(5);
}

std::string program_error_template() {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"error","error":5,"error_message":"program failed","params":[]})";
}

std::string program_ok_template() {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"ok","params":[{"key":"result","value":"{\"status\":\"ok\",\"payload\":\"{}\"}"}]})";
}

std::string exec_temp_root() {
  std::string configured;
  if (gda::cli::platform::env_get_non_empty("GDA_TEST_TMPDIR", configured)) {
    return gda::cli::platform::path_absolute(configured);
  }
  std::string current;
  std::string error;
  if (!gda::cli::platform::fs_current_directory(current, error)) return std::string(".");
  return gda::cli::platform::path_absolute(gda::cli::platform::path_join(current, "gda_test_tmp"));
}

}  // namespace

class ComposedExecLiveTest : public ::testing::Test {
 protected:
  void SetUp() override {
    root_ = gda::cli::platform::path_join(
        exec_temp_root(),
        "gda-exec-live-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" +
            std::to_string(gda::cli::platform::clock_now_millis()));
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(root_, error)) << error;
    project_ = gda::cli::platform::path_join(root_, "project");
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(project_, error)) << error;
    gda::cli::services::target::clear_endpoint_alive_cache();
    write_record();
  }
  void TearDown() override {
    std::string error;
    gda::cli::platform::fs_remove_tree(root_, error);
    gda::cli::services::target::clear_endpoint_alive_cache();
  }
  void write_record() {
    const std::string directory = gda::cli::platform::path_join(
        gda::cli::platform::path_join(gda::cli::platform::path_join(root_, "projects"), "demo"),
        "instances");
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(directory, error)) << error;
    const std::string pid = std::to_string(gda::cli::platform::process_current_pid());
    const std::string body = "{\"instance_id\":\"p1\",\"pid\":" + pid +
        ",\"project_path\":\"" + json_path(project_) +
        "\",\"started_at\":1,\"version\":\"0.4.3\",\"port\":7001,"
        "\"endpoints\":{\"ipc\":{\"kind\":\"tcp\",\"host\":\"127.0.0.1\",\"port\":7001,\"token\":\"tok\"}}}";
    ASSERT_TRUE(gda::cli::platform::fs_write_file(
        gda::cli::platform::path_join(directory, "a.json"), body, error)) << error;
  }
  static std::string json_path(const std::string& path) {
    std::string escaped;
    for (const char ch : path) {
      if (ch == '\\' || ch == '"') escaped.push_back('\\');
      escaped.push_back(ch);
    }
    return escaped;
  }
  int run_get(ExecFakeBus& bus, bool call_wait, const char* wait_text = nullptr,
              const std::string& plugin_root_override = {},
              const std::vector<gda::cli::spec::InvocationPlan>& more = {}) {
    gda::cli::spec::OptionsView options;
    gda::cli::spec::OptionValue project_value;
    project_value.name = "project";
    project_value.type = gda::cli::spec::FlagType::kString;
    project_value.text = project_;
    options.add_keyed("project", project_value);
    if (!call_wait && !wait_text) wait_text = "0";
    if (wait_text != nullptr) {
      gda::cli::spec::OptionValue wait_value;
      wait_value.name = "wait";
      wait_value.type = gda::cli::spec::FlagType::kString;
      wait_value.text = wait_text;
      options.add_keyed("waitText", wait_value);
    }
    gda::cli::spec::InvocationPlan plan;
    plan.verb = gda::cli::spec::Verb::kGet;
    plan.ref.dimension = "scene";
    plan.ref.value = ".";
    plan.member.kind = "property";
    plan.member.name = "name";
    gda::cli::app::CommandContext context;
    context.options = &options;
    context.cwd = project_;
    context.plugin_root = plugin_root_override.empty() ? root_ : plugin_root_override;
    gda::cli::app::ChannelFactory factory =
        [&bus](const gda::cli::services::session::Endpoint&, int, std::string&)
        -> std::unique_ptr<gda::cli::services::session::Channel> {
      std::string tmpl;
      if (!bus.templates.empty()) {
        tmpl = bus.templates[std::min(bus.next, bus.templates.size() - 1)];
      }
      ++bus.next;
      return std::unique_ptr<gda::cli::services::session::Channel>(
          new ExecFakeChannel(&bus, tmpl));
    };
    plan.backend = "godot";
    gda::cli::app::Program program;
    if (!more.empty()) program.command = "batch";
    int status = program.append(context, plan);
    if (status != 0) return status;
    for (const auto& step : more) {
      status = program.append(context, step);
      if (status != 0) return status;
    }
    return gda::cli::app::execute_composed(context, std::move(program), factory);
  }
  static std::string joined_writes(const ExecFakeBus& bus) {
    std::string joined;
    for (const std::string& write : bus.writes) joined += write;
    return joined;
  }
  std::string root_;
  std::string project_;
};

TEST_F(ComposedExecLiveTest, WaitSuccessPollsTaskGetUntilSucceeded) {
  ExecFakeBus bus;
  bus.templates = {pending_template(), task_running_template(), task_succeeded_template()};
  EXPECT_EQ(run_get(bus, true), 0);
  EXPECT_EQ(bus.next, 3u);
  const std::string writes = joined_writes(bus);
  EXPECT_NE(writes.find("\"method\":\"task.get\""), std::string::npos);
  EXPECT_NE(writes.find("task-1"), std::string::npos);
  EXPECT_NE(writes.find("\"key\":\"generation\""), std::string::npos);
}

TEST_F(ComposedExecLiveTest, WaitFetchesFastTerminalResultFromPendingEnvelope) {
  for (const auto& state : {"succeeded", "failed", "cancelled"}) {
    ExecFakeBus bus;
    auto accepted = pending_template();
    accepted.replace(accepted.find("running"), 7, state);
    const bool succeeded = std::string(state) == "succeeded";
    auto final = succeeded ? task_succeeded_template() : task_failed_template();
    if (std::string(state) == "cancelled") final.replace(final.find("failed"), 6, state);
    bus.templates = {accepted, final};
    EXPECT_EQ(run_get(bus, true), succeeded ? 0 : 1) << state;
    EXPECT_EQ(bus.next, 2u) << state;
    EXPECT_NE(joined_writes(bus).find("task.get"), std::string::npos);
  }
}

TEST_F(ComposedExecLiveTest, NoWaitDoesNotFetchFastTask) {
  ExecFakeBus bus;
  auto accepted = pending_template();
  accepted.replace(accepted.find("running"), 7, "failed");
  bus.templates = {accepted};
  EXPECT_EQ(run_get(bus, false), 0);
  EXPECT_EQ(bus.next, 1u);
}

TEST_F(ComposedExecLiveTest, WaitFailedTaskReturnsProgramFailureExit1) {
  ExecFakeBus bus;
  bus.templates = {pending_template(), task_failed_template()};
  EXPECT_EQ(run_get(bus, true), 1);
}

TEST_F(ComposedExecLiveTest, WaitFailedTaskMapsTransportErrorToExit2) {
  ExecFakeBus bus;
  bus.templates = {pending_template(), task_failed_with_error_template(12)};
  EXPECT_EQ(run_get(bus, true), 2);
}

TEST_F(ComposedExecLiveTest, NoWaitReturnsPendingAfterSingleCall) {
  ExecFakeBus bus;
  bus.templates = {pending_template()};
  EXPECT_EQ(run_get(bus, false), 0);
  EXPECT_EQ(bus.next, 1u);
}

TEST_F(ComposedExecLiveTest, WaitTimeoutKeepsPendingSuccess) {
  ExecFakeBus bus;
  bus.templates = {pending_template(), task_running_template()};
  EXPECT_EQ(run_get(bus, false, "0.05"), 0);
  std::size_t requests = 0;
  for (const auto& write : bus.writes) {
    gda::cli::model::JsonValue frame;
    std::string error;
    ASSERT_GE(write.size(), 4u);
    ASSERT_TRUE(gda::cli::model::parse_json(write.substr(4), frame, error)) << error;
    ASSERT_NE(frame.find("kind"), nullptr);
    if (frame.find("kind")->as_string() == "auth") continue;
    ASSERT_NE(frame.find("method"), nullptr);
    EXPECT_EQ(frame.find("method")->as_string(), requests == 0 ? "program.run" : "task.get");
    if (requests > 0) {
      ASSERT_NE(frame.find("params"), nullptr);
      const auto& params = frame.find("params")->items();
      ASSERT_EQ(params.size(), 2u);
      bool task = false, generation = false;
      for (const auto& param : params) {
        ASSERT_NE(param.find("key"), nullptr);
        ASSERT_NE(param.find("value"), nullptr);
        const auto& key = param.find("key")->as_string();
        const auto& value = param.find("value")->as_string();
        task |= key == "task_id" && value == "task-1";
        generation |= key == "generation" && value == "3";
      }
      EXPECT_TRUE(task && generation);
    }
    ++requests;
  }
  EXPECT_GE(requests, 2u);
}

TEST_F(ComposedExecLiveTest, ProgramFailurePropagatesNonZero) {
  ExecFakeBus bus;
  bus.templates = {program_error_template()};
  EXPECT_NE(run_get(bus, false), 0);
}

TEST_F(ComposedExecLiveTest, MissingEndpointFailsWithoutFactory) {
  ExecFakeBus bus;
  bus.templates = {pending_template()};
  const std::string empty_root = gda::cli::platform::path_join(root_, "empty");
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(empty_root, error)) << error;
  EXPECT_EQ(run_get(bus, false, nullptr, empty_root), 2);
  EXPECT_EQ(bus.next, 0u);
}

TEST_F(ComposedExecLiveTest, SingleAndBatchSendOneProgramWithOrderedPlans) {
  using namespace gda::cli;
  auto parsed = spec::parse_composed({"set", "--scene", ".", "--property", "visible",
                                      "--value", "false", "--confirm", "--as", "updated"});
  ASSERT_TRUE(parsed.ok) << parsed.error;
  parsed.plan.backend = "godot";
  for (bool batch : {false, true}) {
    ExecFakeBus bus;
    bus.templates = {program_ok_template()};
    std::vector<spec::InvocationPlan> more;
    if (batch) more.push_back(parsed.plan);
    ASSERT_EQ(run_get(bus, false, nullptr, {}, more), 0);
    ASSERT_EQ(bus.next, 1u);
    ASSERT_EQ(bus.writes.size(), 2u);
    model::JsonValue frame;
    std::string error;
    ASSERT_TRUE(model::parse_json(bus.writes.back().substr(4), frame, error)) << error;
    ASSERT_NE(frame.find("method"), nullptr);
    EXPECT_EQ(frame.find("method")->as_string(), "program.run");
    const auto* params = frame.find("params");
    ASSERT_NE(params, nullptr);
    ASSERT_EQ(params->items().size(), 1u);
    const auto& param = params->items().front();
    ASSERT_EQ(param.size(), 2u);
    ASSERT_NE(param.find("key"), nullptr);
    EXPECT_EQ(param.find("key")->as_string(), "program");
    ASSERT_NE(param.find("value"), nullptr);
    ASSERT_TRUE(param.find("value")->is_string());
    model::JsonValue document;
    ASSERT_TRUE(model::parse_json(param.find("value")->as_string(), document, error)) << error;
    ASSERT_NE(document.find("steps"), nullptr);
    const auto& steps = document.find("steps")->items();
    ASSERT_EQ(steps.size(), batch ? 2u : 1u);
    spec::InvocationPlan first;
    ASSERT_TRUE(spec::plan_from_json(steps.front().dump_compact(), first, error)) << error;
    EXPECT_EQ(first.verb, spec::Verb::kGet);
    EXPECT_EQ(first.member.name, "name");
    if (batch) {
      std::string expected;
      ASSERT_TRUE(spec::plan_to_json(parsed.plan, expected, error));
      EXPECT_EQ(steps.back().dump_compact(), expected);
    }
  }
}


TEST(ComposedExec, AwaitPendingTaskAbortsPersistentTransportFailures) {
  int calls = 0;
  const auto fetch = [&calls]() {
    ++calls;
    gda::cli::app::NativeCall call;
    call.ok = false;
    call.exit_code = 2;
    call.request_sent = false;
    call.message = "native IPC connection failed";
    return call;
  };
  const gda::cli::app::TaskWaitResult outcome = gda::cli::app::await_pending_task(fetch, 30000, 10);
  EXPECT_LE(calls, 8);
  EXPECT_TRUE(outcome.terminal);
  EXPECT_FALSE(outcome.succeeded);
  EXPECT_EQ(outcome.exit_code, 2);
  EXPECT_FALSE(outcome.request_sent);
  EXPECT_NE(outcome.error_message.find("native IPC connection failed"), std::string::npos);
}

TEST(ComposedExec, AwaitPendingTaskRecoversFromTransientFailures) {
  int calls = 0;
  const auto fetch = [&calls]() {
    ++calls;
    gda::cli::app::NativeCall call;
    if (calls <= 2) {
      call.ok = false;
      call.exit_code = 2;
      call.message = "transient failure";
      return call;
    }
    call.ok = true;
    gda::cli::model::JsonValue poll = gda::cli::model::JsonValue::object();
    poll.set("state", gda::cli::model::JsonValue::string("succeeded"));
    poll.set("result", gda::cli::model::JsonValue::string("{\"value\":7}"));
    call.result = poll;
    return call;
  };
  const gda::cli::app::TaskWaitResult outcome = gda::cli::app::await_pending_task(fetch, 5000, 1);
  EXPECT_EQ(calls, 3);
  EXPECT_TRUE(outcome.terminal);
  EXPECT_TRUE(outcome.succeeded);
  EXPECT_EQ(outcome.exit_code, 0);
  EXPECT_TRUE(outcome.request_sent);
}

TEST(ComposedExec, ConcurrentNativeCallsGenerateUniqueRequestIds) {
  using namespace gda::cli;
  std::mutex mutex;
  std::set<std::string> ids;
  std::vector<std::thread> threads;
  for (int t = 0; t < 8; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < 15; ++i) {
        const auto failed_factory = [](const services::session::Endpoint&, int, std::string& out)
            -> std::unique_ptr<services::session::Channel> {
          out = "unavailable";
          return nullptr;
        };
        const app::NativeCall call = app::native_call(services::session::Endpoint(), "hello", {},
                                                      "inst-1", 100, failed_factory, 100);
        std::lock_guard<std::mutex> lock(mutex);
        ids.insert(call.request_id);
      }
    });
  }
  for (auto& thread : threads) thread.join();
  EXPECT_EQ(ids.size(), 120u);
}

TEST(ComposedExec, ExportPresetPathTokenContainsNoTraversal) {
  using gda::cli::app::export_preset_path_token;
  for (const char* hostile : {"../../escape", "..\\..\\evil", "/etc/passwd", "C:\\windows", ".", "..", "",
                              "\x01\x02"}) {
    std::string token;
    const bool ok = export_preset_path_token(hostile, token);
    if (std::string(hostile).empty() || std::string(hostile) == "." || std::string(hostile) == "..") {
      EXPECT_FALSE(ok) << hostile;
      continue;
    }
    ASSERT_TRUE(ok) << hostile;
    EXPECT_FALSE(token.empty());
    EXPECT_EQ(token.find('/'), std::string::npos) << hostile;
    EXPECT_EQ(token.find('\\'), std::string::npos) << hostile;
    EXPECT_EQ(token.find(".."), std::string::npos) << hostile;
    EXPECT_EQ(token.find_first_of("\x01"), std::string::npos) << hostile;
    EXPECT_NE(token.front(), '.');
  }
  std::string token;
  ASSERT_TRUE(export_preset_path_token("Linux/X11", token));
  EXPECT_EQ(token.find('/'), std::string::npos);
}

TEST(ComposedExec, PostAuthRequestFrameAbove8KiBIsAllowed) {
  const std::string big(10000, 'x');
  const std::string frame = gda::cli::services::gcp::build_request_frame(
      "program.run", {{"program", big}}, "inst-1", 1000, "id-1");
  EXPECT_GT(frame.size() + 4, gda::cli::services::session::SessionLimits{}.max_pre_auth_frame_bytes);
  EXPECT_LE(frame.size(), gda::cli::services::session::SessionLimits{}.max_frame_bytes);
}

TEST_F(ComposedExecLiveTest, LaterUnconfirmedStepPreventsEntireRequest) {
  for (const auto& argv : std::vector<std::vector<std::string>>{
           {"delete", "--scene", "Child"}, {"get", "--resource", "res://sample.tres"}}) {
    const auto parsed = gda::cli::spec::parse_composed(argv);
    ASSERT_TRUE(parsed.ok) << parsed.error;
    ExecFakeBus bus;
    EXPECT_EQ(run_get(bus, false, nullptr, {}, {parsed.plan}), 4);
    EXPECT_EQ(bus.next, 0u);
    EXPECT_TRUE(bus.writes.empty());
  }
}