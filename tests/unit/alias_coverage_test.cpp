#include <gtest/gtest.h>

#include "core/command_queue.hpp"
#include "tools/base/dispatch.hpp"
#include "tools/base/register_all.hpp"
#include "tools/base/tool_catalog.hpp"
#include "tools/base/tool_registry.hpp"
#include "support/tool_catalog_baseline.hpp"
#include "util/bm25_index.hpp"

namespace {

struct AliasCoverageTest : ::testing::Test {
  game_develop_autopilot::CommandQueue queue;
  game_develop_autopilot::ToolCatalog catalog;
  game_develop_autopilot::Bm25Index index;

  void SetUp() override {
    const auto registry = game_develop_autopilot::install_tool_handlers(queue, 9541);
    game_develop_autopilot::refresh_derived(registry, catalog, index);
    queue.drain();
  }

  void TearDown() override {
    game_develop_autopilot::dispatch::clear_handlers();
    game_develop_autopilot::clear_active_registry();
  }
};

TEST_F(AliasCoverageTest, RegisteredAliasesResolveWithoutConflicts) {
  const auto registry = game_develop_autopilot::get_active_registry();
  ASSERT_NE(registry, nullptr);
  const auto aliases = registry->alias_map();
  EXPECT_EQ(aliases.size(), gda_test::load_tool_catalog_baseline().expected_alias_count);
  for (const auto &[name, canonical] : aliases) {
    SCOPED_TRACE(name);
    EXPECT_NE(name, canonical);
    EXPECT_EQ(registry->find_any(name), nullptr);
    EXPECT_NE(registry->find_any(canonical), nullptr);
    const auto entry = catalog.get_tool(name);
    ASSERT_TRUE(entry.has_value());
    EXPECT_EQ(entry->name, canonical);
  }
}

} // namespace
