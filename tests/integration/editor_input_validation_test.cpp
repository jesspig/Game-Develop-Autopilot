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
  game_develop_autopilot::util::JsonValue result = call("click_input_mouse", make_args());
  assert_exact_error(result, "missing required parameter: position");
}

TEST_F(EditorInputSuite, ScrollInputMouseInvalidDirection) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["direction"] = game_develop_autopilot::util::JsonValue("sideways");
  game_develop_autopilot::util::JsonValue position(game_develop_autopilot::util::JsonValue::object_tag);
  position["x"] = game_develop_autopilot::util::JsonValue(1);
  position["y"] = game_develop_autopilot::util::JsonValue(1);
  args["position"] = std::move(position);
  game_develop_autopilot::util::JsonValue result = call("scroll_input_mouse", args);
  assert_exact_error(result, "invalid scroll direction: sideways");
}

TEST_F(EditorInputSuite, DragInputMouseMissingTo) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue from(game_develop_autopilot::util::JsonValue::object_tag);
  from["x"] = game_develop_autopilot::util::JsonValue(0);
  from["y"] = game_develop_autopilot::util::JsonValue(0);
  args["from"] = std::move(from);
  game_develop_autopilot::util::JsonValue result = call("drag_input_mouse", args);
  assert_exact_error(result, "missing required parameter: to");
}

TEST_F(EditorInputSuite, TypeInputTextMissingText) {
  game_develop_autopilot::util::JsonValue result = call("type_input_text", make_args());
  assert_exact_error(result, "missing required parameter: text");
}

TEST_F(EditorInputSuite, ClickEditorElementMissingPath) {
  game_develop_autopilot::util::JsonValue result = call("click_editor_element", make_args());
  assert_exact_error(result, "missing required parameter: path");
}

TEST_F(EditorInputSuite, RunEditorShortcutUnknownKey) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["shortcut"] = game_develop_autopilot::util::JsonValue("ctrl+notakey");
  game_develop_autopilot::util::JsonValue result = call("run_editor_shortcut", args);
  assert_exact_error(result, "invalid shortcut key: notakey");
}

} // namespace
