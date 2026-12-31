#include "core/observability/sanitize_policy.hpp"
#include "composition/action_protocol.hpp"
#include "composition/godot_action_catalog.hpp"
#include "composition/program_runner.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

using BoundaryJson = game_develop_autopilot::util::JsonValue;
using namespace game_develop_autopilot::composition;

runner::RunOptions catalog_options(std::string &error) {
  static actions::Catalog catalog;
  EXPECT_TRUE(actions::parse_catalog(godot_action_catalog("inst-1"), catalog, error)) << error;
  runner::RunOptions options;
  options.catalog = &catalog;
  return options;
}

TEST(CompositionBoundaryTest, RedactionTraversesBatchResultsWithoutChangingPublicUtf8) {
  using namespace game_develop_autopilot::sanitize_policy;
  const auto response = BoundaryJson::Parse(R"({"ok":true,"results":[
    {"ok":true,"value":{"name":"场景","accessToken":"private-marker"}}]})");
  const auto sanitized = redact_sensitive_values(response);
  ASSERT_TRUE(sanitized.redacted);
  const auto &value = sanitized.value.At("results")[0].At("value");
  EXPECT_EQ(value.At("accessToken").GetString(), kRedactedValue);
  EXPECT_EQ(value.At("name").GetString(), "场景");
  EXPECT_EQ(sanitized.value.Dump().find("private-marker"), std::string::npos);
}

TEST(CompositionBoundaryTest, ConfirmationInsideArgumentsCannotAuthorizeWrite) {
  std::string error;
  const auto options = catalog_options(error);
  const auto program = BoundaryJson::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"NodeWrite","dimension":"node_property","target":".",
     "args":{"property":"name","value":"x","confirm":true}}]})json");
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const BoundaryJson &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = BoundaryJson::Object{{"applied", true}};
    return outcome;
  };
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(result.error_code, 13);
}

TEST(CompositionBoundaryTest, ResolvedArgumentTypeIsCheckedBeforeExecution) {
  std::string error;
  const auto options = catalog_options(error);
  const auto program = BoundaryJson::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"NodeRead","dimension":"node_property","target":".",
     "args":{"property":"name"},"as":"args"},
    {"action":"NodeWrite","dimension":"node_property","target":".",
     "args":{"property":"name","value":{"$ref":"args"}},"confirm":true}]})json");
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const BoundaryJson &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = BoundaryJson::Object{{"value", 42}};
    return outcome;
  };
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(result.error_code, 23);
  EXPECT_EQ(result.results.Size(), 2u);
}

TEST(CompositionBoundaryTest, ExportInProgressStopsBeforeLaterMutation) {
  std::string error;
  auto options = catalog_options(error);
  options.exporting = true;
  const auto program = BoundaryJson::Parse(R"json({"v":1,"backend":"godot","steps":[
    {"action":"NodeRead","dimension":"node_property","target":".","args":{"property":"name"}},
    {"action":"NodeWrite","dimension":"node_property","target":".",
     "args":{"property":"name","value":"x"},"confirm":true}]})json");
  int calls = 0;
  const auto executor = [&](const std::string &, const std::string &,
                            const std::string &, const BoundaryJson &,
                            const std::vector<std::string> &) {
    ++calls;
    runner::StepOutcome outcome;
    outcome.data = BoundaryJson::Object{{"value", "Root"}};
    return outcome;
  };
  const auto result = runner::run(program, options, executor);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(result.error_code, 11);
  EXPECT_EQ(result.results.Size(), 0u);
}

}
