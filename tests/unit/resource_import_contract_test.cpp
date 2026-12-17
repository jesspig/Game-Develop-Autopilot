#include "tools/base/tool_spec.hpp"
#include "tools/domains/resource/resource_tools.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>

using game_develop_autopilot::SpecTool;
using game_develop_autopilot::ToolBase;
using game_develop_autopilot::util::JsonValue;

namespace {

} // namespace

TEST(ResourceImportContractTest, TerminalWaitParamsAreDeclared) {
  const auto tools = game_develop_autopilot::resource_tools::make_tools();
  const ToolBase *tool = nullptr;
  for (const auto &candidate : tools) {
    if (candidate->meta().name == "resource_import") {
      tool = candidate.get();
      break;
    }
  }
  ASSERT_NE(tool, nullptr);
  const auto *spec_tool = dynamic_cast<const SpecTool *>(tool);
  ASSERT_NE(spec_tool, nullptr);
  const auto &params = spec_tool->spec().params;
  auto has_param = [&params](const std::string &name) {
    for (const auto &param : params) {
      if (param.name == name) return true;
    }
    return false;
  };
  EXPECT_TRUE(has_param("wait"));
  EXPECT_TRUE(has_param("timeout_ms"));
  EXPECT_FALSE(has_param("bogus"));
}

