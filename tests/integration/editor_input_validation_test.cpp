#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;

class EditorInputSuite : public IntegrationHarnessWithAllow {
 public:
  EditorInputSuite() : IntegrationHarnessWithAllow("write") {}
};

game_develop_autopilot::util::JsonValue make_args() {
  return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
}

void assert_exact_error(const game_develop_autopilot::util::JsonValue &result,
                        const std::string &expected) {
  const auto *v = result.Find("error");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsString()) << result.Dump();
  EXPECT_EQ(v->GetString(), expected);
}

TEST_F(EditorInputSuite, ClickInputMouseMissingPosition) {
  auto args = make_args();
  args["action"] = game_develop_autopilot::util::JsonValue("click");
  game_develop_autopilot::util::JsonValue result = call("input_mouse", args);
  assert_exact_error(result, "missing required parameter: position");
}

TEST_F(EditorInputSuite, ScrollInputMouseInvalidDirection) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["direction"] = game_develop_autopilot::util::JsonValue("sideways");
  game_develop_autopilot::util::JsonValue position(game_develop_autopilot::util::JsonValue::object_tag);
  position["x"] = game_develop_autopilot::util::JsonValue(1);
  position["y"] = game_develop_autopilot::util::JsonValue(1);
  args["position"] = std::move(position);
  args["action"] = game_develop_autopilot::util::JsonValue("scroll");
  game_develop_autopilot::util::JsonValue result = call("input_mouse", args);
  assert_exact_error(result, "invalid scroll direction: sideways");
}

TEST_F(EditorInputSuite, DragInputMouseMissingTo) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue from(game_develop_autopilot::util::JsonValue::object_tag);
  from["x"] = game_develop_autopilot::util::JsonValue(0);
  from["y"] = game_develop_autopilot::util::JsonValue(0);
  args["from"] = std::move(from);
  args["action"] = game_develop_autopilot::util::JsonValue("drag");
  game_develop_autopilot::util::JsonValue result = call("input_mouse", args);
  assert_exact_error(result, "missing required parameter: to");
}

TEST_F(EditorInputSuite, TypeInputTextMissingText) {
  auto args = make_args();
  args["action"] = game_develop_autopilot::util::JsonValue("type");
  game_develop_autopilot::util::JsonValue result = call("input_text", args);
  assert_exact_error(result, "missing required parameter: text");
}

TEST_F(EditorInputSuite, ClickEditorElementMissingPath) {
  auto args = make_args();
  args["action"] = game_develop_autopilot::util::JsonValue("click");
  game_develop_autopilot::util::JsonValue result = call("editor_ui_action", args);
  assert_exact_error(result, "missing required parameter: path");
}

TEST_F(EditorInputSuite, RunEditorShortcutUnknownKey) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["shortcut"] = game_develop_autopilot::util::JsonValue("ctrl+notakey");
  args["action"] = game_develop_autopilot::util::JsonValue("shortcut");
  game_develop_autopilot::util::JsonValue result = call("editor_ui_action", args);
  assert_exact_error(result, "invalid shortcut key: notakey");
}

} // namespace
