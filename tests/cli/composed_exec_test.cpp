#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "app/commands/composed_exec.hpp"
#include "app/commands/helpers.hpp"
#include "spec/composed_tokens.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/session/session.hpp"
#include "services/target/probe.hpp"
#include "spec/parse_options.hpp"

TEST(ComposedExec, MapsPlanToApiCall) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kSet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "visible";
  plan.value = gda::cli::model::JsonValue::boolean(false);
  plan.confirm = true;

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "api_call");
  const gda::cli::model::JsonValue* locator = invocation.args.find("locator");
  ASSERT_NE(locator, nullptr);
  EXPECT_EQ(locator->as_string(), "scene:Level/Player");
  const gda::cli::model::JsonValue* method = invocation.args.find("method");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->as_string(), "set");
  const gda::cli::model::JsonValue* call_args = invocation.args.find("args");
  ASSERT_NE(call_args, nullptr);
  EXPECT_EQ(call_args->size(), 2u);
}

TEST(ComposedExec, MapsEveryVerbToExpectedTool) {
  for (int i = 0; i < static_cast<int>(gda::cli::spec::kVerbCount); ++i) {
    gda::cli::spec::InvocationPlan plan;
    plan.verb = static_cast<gda::cli::spec::Verb>(i);
    plan.ref.dimension = "scene";
    plan.ref.value = "Level";
    plan.member.name = "find_children";
    const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
    const std::string verb = gda::cli::spec::verb_name(plan.verb);
    if (plan.verb == gda::cli::spec::Verb::kTree) {
      EXPECT_EQ(invocation.tool, "get_scene_tree") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kList) {
      EXPECT_EQ(invocation.tool, "api_list") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kExec) {
      EXPECT_EQ(invocation.tool, "execute_script") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kFile) {
      EXPECT_EQ(invocation.tool, "os_file_text") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kResource) {
      EXPECT_EQ(invocation.tool, "resource_load") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kTxn) {
      EXPECT_EQ(invocation.tool, "editor_undo") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kWatch) {
      EXPECT_EQ(invocation.tool, "game_scene_tree") << verb;
      continue;
    }
    EXPECT_EQ(invocation.tool, "api_call") << verb;
    const gda::cli::model::JsonValue* method = invocation.args.find("method");
    ASSERT_NE(method, nullptr) << verb;
    EXPECT_FALSE(method->as_string().empty()) << verb;
  }
}

TEST(ComposedExec, UsesSetIndexedForDotPath) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kSet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "transform.origin";
  plan.value = gda::cli::model::JsonValue::array();
  plan.value.push(gda::cli::model::JsonValue::number(1.0));
  plan.confirm = true;

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  const gda::cli::model::JsonValue* method = invocation.args.find("method");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->as_string(), "set_indexed");
  const gda::cli::model::JsonValue* args = invocation.args.find("args");
  ASSERT_NE(args, nullptr);
  ASSERT_EQ(args->size(), 2u);
  EXPECT_EQ(args->items()[0].as_string(), "transform:origin");
}

TEST(ComposedExec, ExpandsCallArgsIntoTopLevelArguments) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kCall;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "method";
  plan.member.name = "find_children";
  plan.call_args = gda::cli::model::JsonValue::array();
  plan.call_args.push(gda::cli::model::JsonValue::string("Enemy*"));
  plan.call_args.push(gda::cli::model::JsonValue::number(2.0));

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  const gda::cli::model::JsonValue* method = invocation.args.find("method");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->as_string(), "find_children");
  const gda::cli::model::JsonValue* args = invocation.args.find("args");
  ASSERT_NE(args, nullptr);
  ASSERT_TRUE(args->is_array());
  ASSERT_EQ(args->size(), 2u);
  EXPECT_EQ(args->items()[0].as_string(), "Enemy*");
  EXPECT_DOUBLE_EQ(args->items()[1].as_number(), 2.0);
}

TEST(ComposedExec, GlobalFlagsFromArgvDoNotLeakIntoCallArgs) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "position",
                                   "--project", "/tmp/some-project", "--format", "json"};
  const gda::cli::spec::ComposedParseResult parsed = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(parsed.ok) << parsed.error;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(parsed.plan);
  const gda::cli::model::JsonValue* call_args = invocation.args.find("args");
  ASSERT_NE(call_args, nullptr);
  ASSERT_EQ(call_args->size(), 1u);
  EXPECT_EQ(call_args->items()[0].as_string(), "position");
}

TEST(ComposedExec, ListVerbBuildsApiListArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kList;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "what";
  plan.member.name = "methods";
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "api_list");
  const gda::cli::model::JsonValue* what = invocation.args.find("what");
  ASSERT_NE(what, nullptr);
  EXPECT_EQ(what->as_string(), "methods");
  EXPECT_EQ(invocation.args.find("method"), nullptr);
}

TEST(ComposedExec, TypeHintIsEmittedForServer) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kSet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "position";
  plan.value = gda::cli::model::JsonValue::array();
  plan.value.push(gda::cli::model::JsonValue::number(15.0));
  plan.value.push(gda::cli::model::JsonValue::number(25.0));
  plan.type_hint = "Vector2";
  plan.confirm = true;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  const gda::cli::model::JsonValue* hint = invocation.args.find("type_hint");
  ASSERT_NE(hint, nullptr);
  EXPECT_EQ(hint->as_string(), "Vector2");
}

TEST(ComposedExec, ExecVerbBuildsExecuteScriptArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kExec;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level";
  plan.value = gda::cli::model::JsonValue::string("1 + 1");
  plan.confirm = true;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "execute_script");
  const gda::cli::model::JsonValue* expression = invocation.args.find("expression");
  ASSERT_NE(expression, nullptr);
  EXPECT_EQ(expression->as_string(), "1 + 1");
  EXPECT_EQ(invocation.args.find("method"), nullptr);
  const gda::cli::model::JsonValue* confirm = invocation.args.find("confirm");
  ASSERT_NE(confirm, nullptr);
  EXPECT_TRUE(confirm->as_boolean());
}

TEST(ComposedExec, FileVerbBuildsOsFileReadArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kFile;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level";
  plan.value = gda::cli::model::JsonValue::string("res://project.godot");
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "os_file_text");
  const gda::cli::model::JsonValue* action = invocation.args.find("action");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->as_string(), "read");
  const gda::cli::model::JsonValue* path = invocation.args.find("path");
  ASSERT_NE(path, nullptr);
  EXPECT_EQ(path->as_string(), "res://project.godot");
}

TEST(ComposedExec, ResourceVerbBuildsLoadArgsFromRef) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kResource;
  plan.ref.dimension = "resource";
  plan.ref.value = "res://hero.tres";
  plan.confirm = true;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "resource_load");
  const gda::cli::model::JsonValue* action = invocation.args.find("action");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->as_string(), "load");
  const gda::cli::model::JsonValue* path = invocation.args.find("path");
  ASSERT_NE(path, nullptr);
  EXPECT_EQ(path->as_string(), "res://hero.tres");
}

TEST(ComposedExec, ResourceVerbFallsBackToValuePath) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kResource;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level";
  plan.value = gda::cli::model::JsonValue::string("res://hero.tres");
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "resource_load");
  const gda::cli::model::JsonValue* path = invocation.args.find("path");
  ASSERT_NE(path, nullptr);
  EXPECT_EQ(path->as_string(), "res://hero.tres");
}

TEST(ComposedExec, TxnVerbBuildsEditorUndoCreateArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kTxn;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level";
  plan.value = gda::cli::model::JsonValue::string("Move player");
  plan.confirm = true;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "editor_undo");
  const gda::cli::model::JsonValue* action = invocation.args.find("action");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->as_string(), "create");
  const gda::cli::model::JsonValue* name = invocation.args.find("name");
  ASSERT_NE(name, nullptr);
  EXPECT_EQ(name->as_string(), "Move player");
  const gda::cli::model::JsonValue* confirm = invocation.args.find("confirm");
  ASSERT_NE(confirm, nullptr);
  EXPECT_TRUE(confirm->as_boolean());
}

TEST(ComposedExec, WatchVerbBuildsGameSceneTreeTimerArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kWatch;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level";
  plan.value = gda::cli::model::JsonValue::number(1.5);
  plan.confirm = true;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "game_scene_tree");
  const gda::cli::model::JsonValue* action = invocation.args.find("action");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->as_string(), "create_timer");
  const gda::cli::model::JsonValue* delay = invocation.args.find("delay_sec");
  ASSERT_NE(delay, nullptr);
  EXPECT_DOUBLE_EQ(delay->as_number(), 1.5);
  const gda::cli::model::JsonValue* confirm = invocation.args.find("confirm");
  ASSERT_NE(confirm, nullptr);
  EXPECT_TRUE(confirm->as_boolean());
}

TEST(ComposedExec, MapsProcessToolCallToDirectToolArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kCall;
  plan.ref.dimension = "process";
  plan.ref.value = "game_script";
  plan.call_args = gda::cli::model::JsonValue::object();
  plan.call_args.set("action", gda::cli::model::JsonValue::string("execute"));
  plan.call_args.set("script_action", gda::cli::model::JsonValue::string("script"));
  plan.call_args.set("source_code", gda::cli::model::JsonValue::string("return 1"));
  plan.confirm = true;

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "game_script");
  const gda::cli::model::JsonValue* action = invocation.args.find("action");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->as_string(), "execute");
  const gda::cli::model::JsonValue* source = invocation.args.find("source_code");
  ASSERT_NE(source, nullptr);
  EXPECT_EQ(source->as_string(), "return 1");
  const gda::cli::model::JsonValue* confirm = invocation.args.find("confirm");
  ASSERT_NE(confirm, nullptr);
  EXPECT_TRUE(confirm->as_boolean());
  EXPECT_EQ(invocation.args.find("locator"), nullptr);
  EXPECT_EQ(invocation.args.find("method"), nullptr);
}

TEST(ComposedExec, MapsReadOnlyGameToolCallWithFlatArgs) {
  const char* const tools[] = {"get_game_state", "get_game_ui", "get_game_evidence",
                               "get_game_log_entries"};
  for (const char* tool : tools) {
    gda::cli::spec::InvocationPlan plan;
    plan.verb = gda::cli::spec::Verb::kCall;
    plan.ref.dimension = "process";
    plan.ref.value = tool;
    plan.call_args = gda::cli::model::JsonValue::object();
    plan.call_args.set("action", gda::cli::model::JsonValue::string("status"));
    const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
    EXPECT_EQ(invocation.tool, tool);
    const gda::cli::model::JsonValue* action = invocation.args.find("action");
    ASSERT_NE(action, nullptr) << tool;
    EXPECT_EQ(action->as_string(), "status") << tool;
    EXPECT_EQ(invocation.args.find("locator"), nullptr) << tool;
  }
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
  const gda::cli::model::JsonValue* status = payload.find("status");
  ASSERT_NE(status, nullptr);
  EXPECT_EQ(status->as_string(), "ok");
  const gda::cli::model::JsonValue* body = payload.find("payload");
  ASSERT_NE(body, nullptr);
  EXPECT_EQ(body->as_string(), "{\"value\":42}");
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

TEST(ComposedExec, WaitBudgetFromOptions) {
  gda::cli::spec::OptionsView waited;
  gda::cli::spec::OptionValue wait_value;
  wait_value.name = "wait";
  wait_value.type = gda::cli::spec::FlagType::kString;
  wait_value.text = "5";
  waited.add_keyed("waitText", wait_value);
  EXPECT_EQ(gda::cli::app::wait_timeout_millis(waited), 5000);
  gda::cli::spec::OptionsView untouched;
  EXPECT_EQ(gda::cli::app::wait_timeout_millis(untouched), 0);
  gda::cli::spec::OptionsView call_waited;
  gda::cli::spec::OptionValue call_wait_value;
  call_wait_value.name = "call-wait";
  call_wait_value.type = gda::cli::spec::FlagType::kBoolean;
  call_wait_value.boolean = true;
  call_waited.add_keyed("callWait", call_wait_value);
  EXPECT_EQ(gda::cli::app::wait_timeout_millis(call_waited), 30000);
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

std::string tool_error_template() {
  return R"({"v":1,"kind":"response","id":"r-{id}","status":"error","error":5,"error_message":"tool exploded","params":[]})";
}

std::string tool_ok_template() {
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
        "\",\"started_at\":1,\"version\":\"0.4.1-dev\",\"port\":7001,"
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
  int run_plan(const gda::cli::spec::InvocationPlan& plan,
               const gda::cli::spec::OptionsView& options, ExecFakeBus& bus) {
    gda::cli::app::CommandContext context;
    context.options = &options;
    context.cwd = project_;
    context.plugin_root = root_;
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
    return gda::cli::app::execute_composed(context, plan, factory);
  }
  int run_get(ExecFakeBus& bus, bool call_wait, const char* wait_text = nullptr,
              const std::string& plugin_root_override = std::string()) {
    gda::cli::spec::OptionsView options;
    gda::cli::spec::OptionValue project_value;
    project_value.name = "project";
    project_value.type = gda::cli::spec::FlagType::kString;
    project_value.text = project_;
    options.add_keyed("project", project_value);
    if (call_wait) {
      gda::cli::spec::OptionValue bool_value;
      bool_value.name = "call-wait";
      bool_value.type = gda::cli::spec::FlagType::kBoolean;
      bool_value.boolean = true;
      options.add_keyed("callWait", bool_value);
    }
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
    return gda::cli::app::execute_composed(context, plan, factory);
  }
  int run_tool_call(ExecFakeBus& bus, const std::string& tool,
                    const gda::cli::model::JsonValue& args, bool confirm,
                    const std::string& args_file = std::string()) {
    gda::cli::spec::OptionsView options;
    gda::cli::spec::OptionValue project_value;
    project_value.name = "project";
    project_value.type = gda::cli::spec::FlagType::kString;
    project_value.text = project_;
    options.add_keyed("project", project_value);
    if (!args_file.empty()) {
      gda::cli::spec::OptionValue file_value;
      file_value.name = "args-file";
      file_value.type = gda::cli::spec::FlagType::kString;
      file_value.text = args_file;
      options.add_keyed("argsFileText", file_value);
    }
    gda::cli::spec::InvocationPlan plan;
    plan.verb = gda::cli::spec::Verb::kCall;
    plan.ref.dimension = "process";
    plan.ref.value = tool;
    plan.call_args = args;
    plan.confirm = confirm;
    return run_plan(plan, options, bus);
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

TEST_F(ComposedExecLiveTest, WaitFailedTaskReturnsToolFailureExit1) {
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
  EXPECT_GE(bus.next, 3u);
}

TEST_F(ComposedExecLiveTest, ToolFailurePropagatesNonZero) {
  ExecFakeBus bus;
  bus.templates = {tool_error_template()};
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

TEST_F(ComposedExecLiveTest, ProcessToolCallSendsToolAndFlatArgs) {
  ExecFakeBus bus;
  bus.templates = {tool_ok_template()};
  gda::cli::model::JsonValue args = gda::cli::model::JsonValue::object();
  args.set("action", gda::cli::model::JsonValue::string("queue"));
  args.set("type", gda::cli::model::JsonValue::string("key"));
  args.set("keycode", gda::cli::model::JsonValue::string("A"));
  EXPECT_EQ(run_tool_call(bus, "game_input", args, true), 0);
  const std::string writes = joined_writes(bus);
  EXPECT_NE(writes.find("\"key\":\"tool\",\"value\":\"game_input\""), std::string::npos);
  EXPECT_NE(writes.find("\"key\":\"action\",\"value\":\"queue\""), std::string::npos);
  EXPECT_NE(writes.find("\"key\":\"keycode\",\"value\":\"A\""), std::string::npos);
  EXPECT_NE(writes.find("\"key\":\"confirm\",\"value\":\"true\""), std::string::npos);
  EXPECT_EQ(writes.find("\"key\":\"locator\""), std::string::npos);
  EXPECT_EQ(writes.find("\"key\":\"method\""), std::string::npos);
}

TEST_F(ComposedExecLiveTest, ProcessToolCallMergesArgsFileObject) {
  const std::string args_file = gda::cli::platform::path_join(root_, "tool-args.json");
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_write_file(
      args_file, "{\"action\":\"elements\",\"visible_only\":true}", error)) << error;
  ExecFakeBus bus;
  bus.templates = {tool_ok_template()};
  EXPECT_EQ(run_tool_call(bus, "get_game_ui", gda::cli::model::JsonValue(), true, args_file), 0);
  const std::string writes = joined_writes(bus);
  EXPECT_NE(writes.find("\"key\":\"tool\",\"value\":\"get_game_ui\""), std::string::npos);
  EXPECT_NE(writes.find("\"key\":\"action\",\"value\":\"elements\""), std::string::npos);
  EXPECT_NE(writes.find("\"key\":\"visible_only\",\"value\":\"true\""), std::string::npos);
}


