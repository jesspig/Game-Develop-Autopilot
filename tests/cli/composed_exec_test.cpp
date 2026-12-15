#include <gtest/gtest.h>

#include <string>

#include "app/commands/composed_exec.hpp"
#include "app/commands/helpers.hpp"
#include "spec/composed_tokens.hpp"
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
  EXPECT_EQ(args->items()[0].as_string(), "transform.origin");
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

