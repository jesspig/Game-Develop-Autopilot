#include <gtest/gtest.h>

#include <functional>
#include <mutex>
#include <string>

#include "core/command_queue.hpp"
#include "tools/base/dispatch.hpp"
#include "tools/base/job_wait.hpp"
#include "tools/base/dynamic_spec_store.hpp"
#include "tools/base/register_all.hpp"
#include "tools/base/runtime_ops.hpp"
#include "tools/base/tool_catalog.hpp"
#include "tools/base/tool_spec.hpp"
#include "util/bm25_index.hpp"
#include "util/json_value.hpp"

namespace {

using game_develop_autopilot::ToolCatalog;
using game_develop_autopilot::ToolSpec;
using game_develop_autopilot::ToolSurfaceMode;
using game_develop_autopilot::util::JsonValue;

class DirectToolThreadingFixture : public ::testing::Test {
protected:
  void SetUp() override {
    queue_.drain();
    const auto registry = game_develop_autopilot::install_tool_handlers(
        queue_, 9541, ToolSurfaceMode::Meta);
    game_develop_autopilot::refresh_derived(registry, catalog_, index_);
    game_develop_autopilot::runtime_ops::set_editor_queue(&queue_);
    game_develop_autopilot::dynamic_specs::enabled().store(true);
  }

  void TearDown() override {
    {
      std::lock_guard<std::mutex> lock(game_develop_autopilot::dynamic_specs::mutex());
      game_develop_autopilot::dynamic_specs::store().clear();
    }
    game_develop_autopilot::refresh_dynamic_tools();
    game_develop_autopilot::clear_active_registry();
    game_develop_autopilot::dispatch::clear_handlers();
    game_develop_autopilot::runtime_ops::set_editor_queue(nullptr);
  }

  void add_dynamic(const std::string &name,
                   std::function<JsonValue(const JsonValue &)> handler) {
    ToolSpec spec{name, "Deferred threading test tool", "Testing", {"dynamic"}};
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

TEST_F(DirectToolThreadingFixture, DirectToolKeepsDeferredMarkerForTransportThread) {
  add_dynamic("direct_threading_pending", [](const JsonValue &) {
    const std::string task_id =
        game_develop_autopilot::job_wait::start("pending", 4242, 100, std::string());
    return game_develop_autopilot::job_wait::mark(task_id, 4242, 100);
  });
  game_develop_autopilot::refresh_dynamic_tools();
  game_develop_autopilot::refresh_derived(game_develop_autopilot::get_active_registry(), catalog_, index_);

  const JsonValue args = JsonValue::Parse(
      R"({"name":"direct_threading_pending","arguments":{}})");
  const JsonValue result = game_develop_autopilot::dispatch::call_handler(
      "direct_threading_pending", args, game_develop_autopilot::dispatch::capture_depth_context());

  ASSERT_TRUE(result.IsObject());
  EXPECT_NE(result.Find("__gda_job_task"), nullptr);
  EXPECT_EQ(result.Dump().find("pending request not found"), std::string::npos);
}


