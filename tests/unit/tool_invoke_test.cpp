
#include "core/command_queue.hpp"
#include "core/observability/monitor.hpp"
#include "tools/base/dispatch.hpp"
#include "tools/base/runtime_ops.hpp"
#include "tools/base/tool_invoke.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <future>
#include <string>
#include <thread>

using game_develop_autopilot::tools::invoke_depth;
using game_develop_autopilot::tools::invoke_tool;

namespace {

std::string error_of(const game_develop_autopilot::util::JsonValue &value) {
  if (!value.IsObject()) {
    return "<non-object>";
  }
  const game_develop_autopilot::util::JsonValue *err = value.Find("error");
  if (err == nullptr) {
    return "<no error>";
  }
  return err->GetString();
}

std::string code_of(const game_develop_autopilot::util::JsonValue &value) {
  if (!value.IsObject()) {
    return "<non-object>";
  }
  const game_develop_autopilot::util::JsonValue *code = value.Find("code");
  return code != nullptr && code->IsString() ? code->GetString()
                                             : std::string("<no code>");
}

} // namespace

class ToolInvokeTest : public ::testing::Test {
protected:
  game_develop_autopilot::CommandQueue queue;

  void SetUp() override {
    queue.drain();
    game_develop_autopilot::runtime_ops::set_editor_queue(&queue);
    game_develop_autopilot::dispatch::replace_handlers({}, {});
  }

  void TearDown() override {
    game_develop_autopilot::dispatch::clear_handlers();
    game_develop_autopilot::runtime_ops::set_editor_queue(nullptr);
  }
};

TEST_F(ToolInvokeTest, UnknownToolPassthrough) {
  const game_develop_autopilot::util::JsonValue result = invoke_tool("x", game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_NE(error_of(result).find("domain tool 'x' not found"),
            std::string::npos);
  EXPECT_EQ(invoke_depth(), 0);
}

TEST_F(ToolInvokeTest, SuccessPassthrough) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"echo", [](const game_develop_autopilot::util::JsonValue &) {
          return game_develop_autopilot::util::JsonValue::Parse(R"({"result": 42})");
        }}},
      {});
  const game_develop_autopilot::util::JsonValue result =
      invoke_tool("echo", game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_EQ(error_of(result), "<no error>");
  const game_develop_autopilot::util::JsonValue *value = result.Find("result");
  ASSERT_NE(value, nullptr);
  ASSERT_TRUE(value->IsInt());
  EXPECT_EQ(value->GetInt(), 42);
  EXPECT_EQ(invoke_depth(), 0);
}

TEST_F(ToolInvokeTest, PendingGuard) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"p", [](const game_develop_autopilot::util::JsonValue &) {
          return game_develop_autopilot::util::JsonValue::Parse(R"({"__gda_job_task": "task-7"})");
        }}},
      {});
  const game_develop_autopilot::util::JsonValue result = invoke_tool("p", game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_EQ(error_of(result),
            "cannot invoke async tool 'p' from within another tool on the "
            "main thread");
  EXPECT_EQ(invoke_depth(), 0);
}

TEST_F(ToolInvokeTest, DirectDispatchRecursionUsesTheSameGuard) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"direct_a",
        [](const game_develop_autopilot::util::JsonValue &args) {
          return game_develop_autopilot::dispatch::call_handler(
              "direct_b", args,
              game_develop_autopilot::dispatch::capture_depth_context());
        }},
       {"direct_b",
        [](const game_develop_autopilot::util::JsonValue &args) {
          return game_develop_autopilot::dispatch::call_handler(
              "direct_a", args,
              game_develop_autopilot::dispatch::capture_depth_context());
        }}},
      {});

  const game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::dispatch::call_handler("direct_a",
                                               game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_EQ(code_of(result), "depth_exceeded");
  EXPECT_EQ(invoke_depth(), 0);
}

TEST_F(ToolInvokeTest, ExplicitDepthSurvivesDispatchToTheMainThread) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"outer",
        [](const game_develop_autopilot::util::JsonValue &) {
          EXPECT_EQ(invoke_depth(), 8);
          EXPECT_EQ(game_develop_autopilot::tools::current_trace_id(),
                    "trace-cross-thread");
          EXPECT_EQ(game_develop_autopilot::tools::current_span_id(),
                    "span-parent");
          EXPECT_EQ(game_develop_autopilot::monitor::current_request_id(),
                    "request-cross-thread");
          return game_develop_autopilot::dispatch::call_handler(
              "inner", game_develop_autopilot::util::JsonValue::Parse("{}"),
              game_develop_autopilot::dispatch::capture_depth_context());
        }}},
      {});

  game_develop_autopilot::dispatch::DepthContext ctx;
  ctx.depth = 7;
  ctx.trace_id = "trace-cross-thread";
  ctx.span_id = "span-parent";
  ctx.request_id = "request-cross-thread";
  auto future = std::async(std::launch::async, [ctx] {
    return game_develop_autopilot::dispatch::call_handler(
        "outer", game_develop_autopilot::util::JsonValue::Parse("{}"), ctx);
  });

  bool ready = false;
  for (int i = 0; i < 1000 && !ready; ++i) {
    ready = future.wait_for(std::chrono::milliseconds(1)) ==
            std::future_status::ready;
    queue.drain();
  }
  ASSERT_TRUE(ready);
  const game_develop_autopilot::util::JsonValue result = future.get();
  EXPECT_EQ(code_of(result), "depth_exceeded");
  EXPECT_EQ(invoke_depth(), 0);
}

TEST_F(ToolInvokeTest, DepthResetsAfterOverflow) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"ok", [](const game_develop_autopilot::util::JsonValue &) {
          return game_develop_autopilot::util::JsonValue::Parse(R"({"result":true})");
        }}},
      {});
  const game_develop_autopilot::util::JsonValue overflow =
      game_develop_autopilot::dispatch::call_handler(
          "ok", game_develop_autopilot::util::JsonValue::Parse("{}"),
          game_develop_autopilot::dispatch::DepthContext{8});
  EXPECT_EQ(code_of(overflow), "depth_exceeded");

  const game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::dispatch::call_handler("ok",
                                               game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_EQ(code_of(result), "<no code>");
  EXPECT_EQ(invoke_depth(), 0);
}

TEST_F(ToolInvokeTest, CodeExecuteHandlerNestedCallsUseTheSameGuard) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"code_execute", [](const game_develop_autopilot::util::JsonValue &args) {
          return game_develop_autopilot::dispatch::call_handler(
              "code_execute", args,
              game_develop_autopilot::dispatch::capture_depth_context());
        }}},
      {});
  const game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::dispatch::call_handler("code_execute",
                                               game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_EQ(code_of(result), "depth_exceeded");
}

TEST_F(ToolInvokeTest, DepthGuard) {
  game_develop_autopilot::dispatch::replace_handlers(
      {{"a",
        [](const game_develop_autopilot::util::JsonValue &args) { return invoke_tool("b", args); }},
       {"b",
        [](const game_develop_autopilot::util::JsonValue &args) { return invoke_tool("a", args); }}},
      {});
  const game_develop_autopilot::util::JsonValue result = invoke_tool("a", game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_NE(error_of(result).find("tool invoke depth exceeded (max 8)"),
            std::string::npos);
  EXPECT_EQ(invoke_depth(), 0);
}
