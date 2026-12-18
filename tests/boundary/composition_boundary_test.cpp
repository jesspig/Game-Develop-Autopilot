#include "composition/program.hpp"
#include "core/observability/sanitize_policy.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {

using BoundaryJson = game_develop_autopilot::util::JsonValue;
using game_develop_autopilot::composition::run_program;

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

TEST(CompositionBoundaryTest, ConfirmationInsideArgumentsCannotAuthorizeSceneChanges) {
  const auto program = BoundaryJson::Parse(R"({"steps":[
    {"backend":"godot","verb":"create","ref":{"dimension":"class","value":"Node"},"confirm":true},
    {"backend":"godot","verb":"save","ref":{"dimension":"scene","value":"."},
     "call_args":{"path":"res://demo.tscn","confirm":true}}]})");
  int calls = 0;
  const auto response = run_program(program, [&](const BoundaryJson &) {
    ++calls;
    return BoundaryJson::Parse(R"({"ok":true,"value":null})");
  });
  EXPECT_EQ(calls, 0);
  EXPECT_FALSE(response.At("ok").GetBool());
  EXPECT_NE(response.At("error").GetString().find("confirm"), std::string::npos);
}

TEST(CompositionBoundaryTest, ResolvedArgumentTypeIsCheckedBeforeExecution) {
  const auto program = BoundaryJson::Parse(R"({"steps":[
    {"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"as":"args"},
    {"backend":"godot","verb":"create","ref":{"dimension":"class","value":"Node"},
     "call_args":{"$ref":"args"},"confirm":true}]})");
  int calls = 0;
  const auto response = run_program(program, [&](const BoundaryJson &) {
    ++calls;
    return BoundaryJson::Parse(R"({"ok":true,"value":[]})");
  });
  EXPECT_EQ(calls, 1);
  EXPECT_FALSE(response.At("ok").GetBool());
  EXPECT_EQ(response.At("results").Size(), 2u);
}

TEST(CompositionBoundaryTest, OversizedResultStopsBeforeLaterMutation) {
  const auto program = BoundaryJson::Parse(R"({"steps":[
    {"backend":"godot","verb":"tree","ref":{"dimension":"scene","value":"."}},
    {"backend":"godot","verb":"delete","ref":{"dimension":"scene","value":"Child"},"confirm":true}]})");
  int calls = 0;
  const auto response = run_program(program, [&](const BoundaryJson &) -> BoundaryJson {
    ++calls;
    return BoundaryJson::Object{{"ok", true}, {"value", std::string(4194304, 'x')}};
  });
  EXPECT_EQ(calls, 1);
  EXPECT_FALSE(response.At("ok").GetBool());
  ASSERT_EQ(response.At("results").Size(), 1u);
  EXPECT_FALSE(response.At("results")[0].Contains("value"));
}

}
