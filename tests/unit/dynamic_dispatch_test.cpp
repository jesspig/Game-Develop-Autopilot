#include <gtest/gtest.h>


#include <atomic>
#include <functional>
#include <mutex>
#include <string>

#include "core/command_queue.hpp"
#include "tools/base/dispatch.hpp"
#include "tools/base/dynamic_spec_store.hpp"
#include "tools/base/register_all.hpp"
#include "tools/base/runtime_ops.hpp"
#include "tools/base/tool_catalog.hpp"
#include "tools/base/tool_registry.hpp"
#include "tools/base/tool_spec.hpp"
#include "util/bm25_index.hpp"

namespace {

using game_develop_autopilot::ToolCatalog;
using game_develop_autopilot::ToolSpec;
using game_develop_autopilot::ToolSurfaceMode;

std::string code_of(const game_develop_autopilot::util::JsonValue &value) {
  const game_develop_autopilot::util::JsonValue *code = value.Find("code");
  return code != nullptr && code->IsString() ? code->GetString()
                                             : std::string();
}

class DynamicDispatchFixture : public ::testing::Test {
protected:
  void SetUp() override {
    queue_.drain();
    const auto registry = game_develop_autopilot::install_tool_handlers(
        queue_, 9540, ToolSurfaceMode::Meta);
    game_develop_autopilot::refresh_derived(registry, catalog_, index_);
    game_develop_autopilot::runtime_ops::set_editor_queue(&queue_);
    game_develop_autopilot::dynamic_specs::enabled().store(true);
  }

  void TearDown() override {
    {
      std::lock_guard<std::mutex> lock(game_develop_autopilot::dynamic_specs::mutex());
      game_develop_autopilot::dynamic_specs::store().clear();
    }
    game_develop_autopilot::dynamic_specs::enabled().store(true);
    game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);
    game_develop_autopilot::clear_active_registry();
    game_develop_autopilot::dispatch::clear_handlers();
    game_develop_autopilot::runtime_ops::set_editor_queue(nullptr);
  }

  void add_dynamic(
      const std::string &name,
      std::function<game_develop_autopilot::util::JsonValue(const game_develop_autopilot::util::JsonValue &)> handler) {
    ToolSpec spec{name, "Dynamic test tool", "Testing", {"dynamic"}};
    spec.side_effect = game_develop_autopilot::SideEffect::None;
    spec.flags = game_develop_autopilot::tool_flags::kDynamic;
    spec.handler = std::move(handler);
    std::lock_guard<std::mutex> lock(game_develop_autopilot::dynamic_specs::mutex());
    game_develop_autopilot::dynamic_specs::store().push_back(std::move(spec));
  }

  game_develop_autopilot::CommandQueue queue_;
  ToolCatalog catalog_;
  game_develop_autopilot::Bm25Index index_;
};

} // namespace


TEST_F(DynamicDispatchFixture, DynamicHandlerRecursionUsesUnifiedDispatchDepth) {
  add_dynamic("dynamic_recursive", [](const game_develop_autopilot::util::JsonValue &args) {
    return game_develop_autopilot::dispatch::call_handler(
        "dynamic_recursive", args,
        game_develop_autopilot::dispatch::capture_depth_context());
  });
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);

  const game_develop_autopilot::util::JsonValue result = game_develop_autopilot::dispatch::call_handler(
      "dynamic_recursive", game_develop_autopilot::util::JsonValue::Parse("{}"),
      game_develop_autopilot::dispatch::capture_depth_context());
  EXPECT_EQ(code_of(result), "depth_exceeded");
}

TEST_F(DynamicDispatchFixture, DisabledToolsDisappearAndCallsAreRejected) {
  std::atomic<int> calls{0};
  add_dynamic("toggle_tool", [&calls](const game_develop_autopilot::util::JsonValue &) {
    calls.fetch_add(1);
    return game_develop_autopilot::util::JsonValue::Parse(R"({"result":"ok"})");
  });
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);

  ASSERT_TRUE(catalog_.get_tool("toggle_tool").has_value());
  ASSERT_NE(game_develop_autopilot::get_active_registry()->find("toggle_tool"),
            nullptr);
  EXPECT_EQ(code_of(game_develop_autopilot::dispatch::call_handler(
                "toggle_tool", game_develop_autopilot::util::JsonValue::Parse("{}"))),
            std::string());
  EXPECT_EQ(calls.load(), 1);

  game_develop_autopilot::dynamic_specs::enabled().store(false);
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);

  EXPECT_FALSE(catalog_.get_tool("toggle_tool").has_value());
  EXPECT_EQ(game_develop_autopilot::get_active_registry()->find("toggle_tool"),
            nullptr);
  const game_develop_autopilot::util::JsonValue disabled = game_develop_autopilot::dispatch::call_handler(
      "toggle_tool", game_develop_autopilot::util::JsonValue::Parse("{}"));
  EXPECT_NE(disabled.Dump().find("not found"), std::string::npos);
  EXPECT_EQ(calls.load(), 1);

  game_develop_autopilot::dynamic_specs::enabled().store(true);
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);
  EXPECT_TRUE(catalog_.get_tool("toggle_tool").has_value());
  EXPECT_EQ(code_of(game_develop_autopilot::dispatch::call_handler(
                "toggle_tool", game_develop_autopilot::util::JsonValue::Parse("{}"))),
            std::string());
  EXPECT_EQ(calls.load(), 2);
}

TEST_F(DynamicDispatchFixture, ZeroParamDynamicToolRejectsNonObjectArguments) {
  add_dynamic("zero_param", [](const game_develop_autopilot::util::JsonValue &) {
    return game_develop_autopilot::util::JsonValue::Parse(R"({"result":"ok"})");
  });
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);

  const game_develop_autopilot::util::JsonValue result = game_develop_autopilot::dispatch::call_handler(
      "zero_param", game_develop_autopilot::util::JsonValue::Parse("[]"));
  EXPECT_EQ(code_of(result), "invalid_type");
}

TEST_F(DynamicDispatchFixture, InvalidDynamicDefinitionsFailClosedAtRuntime) {
  ToolSpec duplicate{"duplicate_params", "d", "Testing", {}};
  duplicate.side_effect = game_develop_autopilot::SideEffect::None;
  duplicate.flags = game_develop_autopilot::tool_flags::kDynamic;
  duplicate.params = {{"value", "string", "", false},
                      {"value", "integer", "", false}};
  duplicate.handler = [](const game_develop_autopilot::util::JsonValue &) {
    return game_develop_autopilot::util::JsonValue::Parse(R"({"result":"ok"})");
  };

  ToolSpec unsupported{"unsupported_param", "d", "Testing", {}};
  unsupported.side_effect = game_develop_autopilot::SideEffect::None;
  unsupported.flags = game_develop_autopilot::tool_flags::kDynamic;
  unsupported.params = {{"value", "unknown_kind", "", false}};
  unsupported.handler = duplicate.handler;

  {
    std::lock_guard<std::mutex> lock(game_develop_autopilot::dynamic_specs::mutex());
    game_develop_autopilot::dynamic_specs::store().push_back(std::move(duplicate));
    game_develop_autopilot::dynamic_specs::store().push_back(std::move(unsupported));
  }
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);

  EXPECT_EQ(code_of(game_develop_autopilot::dispatch::call_handler(
                "duplicate_params", game_develop_autopilot::util::JsonValue::Parse("{}"))),
            "invalid_tool_definition");
  EXPECT_EQ(code_of(game_develop_autopilot::dispatch::call_handler(
                "unsupported_param", game_develop_autopilot::util::JsonValue::Parse("{}"))),
            "invalid_tool_definition");
}