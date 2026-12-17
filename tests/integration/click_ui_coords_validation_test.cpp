#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;

class ClickUiCoordsSuite : public IntegrationHarnessWithAllow {
 public:
  ClickUiCoordsSuite() : IntegrationHarnessWithAllow("game_runtime") {}
};

game_develop_autopilot::util::JsonValue make_args() {
  game_develop_autopilot::util::JsonValue args(game_develop_autopilot::util::JsonValue::object_tag);
  args["confirm"] = game_develop_autopilot::util::JsonValue(true);
  return args;
}

void assert_exact_error(const game_develop_autopilot::util::JsonValue &result,
                        const std::string &expected) {
  const auto *v = result.Find("error");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsString()) << result.Dump();
  EXPECT_EQ(v->GetString(), expected);
}

TEST_F(ClickUiCoordsSuite, ClickMissingPathAndText) {
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", make_args());
  assert_exact_error(
      result,
      "missing required parameter: path or text (non-empty node path "
      "from get_game_ui_elements, or visible element text; path takes "
      "priority when both are given)");
}

TEST_F(ClickUiCoordsSuite, ClickPathWrongTypeReportsMissingPathOrText) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue(7);
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result, "invalid parameter: path must be a string");
}

TEST_F(ClickUiCoordsSuite, ClickButtonIndexOutOfRange) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  args["button_index"] = game_develop_autopilot::util::JsonValue(0);
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(
      result,
      "button_index must be an integer between 1 and 3 (1=left, 2=right, "
      "3=middle)");
}

TEST_F(ClickUiCoordsSuite, ClickDoubleClickWrongType) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  args["double_click"] = game_develop_autopilot::util::JsonValue("yes");
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result, "invalid parameter: double_click must be a boolean");
}

TEST_F(ClickUiCoordsSuite, ClickMaxElementsNonPositive) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  args["max_elements"] = game_develop_autopilot::util::JsonValue(0);
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result, "max_elements must be a positive integer");
}

TEST_F(ClickUiCoordsSuite, ClickTimeoutOutOfRange) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  args["timeout_ms"] = game_develop_autopilot::util::JsonValue(0);
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result,
                     "timeout_ms must be an integer between 1 and 25000");
}

TEST_F(ClickUiCoordsSuite, ClickUnknownParameterWindowPosition) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  game_develop_autopilot::util::JsonValue window_position(game_develop_autopilot::util::JsonValue::object_tag);
  window_position["x"] = game_develop_autopilot::util::JsonValue(640);
  window_position["y"] = game_develop_autopilot::util::JsonValue(360);
  args["window_position"] = std::move(window_position);
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result, "unknown parameter: window_position");
}

TEST_F(ClickUiCoordsSuite, ClickUnknownParameterCoordSpace) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  args["coord_space"] = game_develop_autopilot::util::JsonValue("viewport");
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result, "unknown parameter: coord_space");
}

TEST_F(ClickUiCoordsSuite, ClickUnknownParameterWindowRect) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["path"] = game_develop_autopilot::util::JsonValue("Hud/Start");
  game_develop_autopilot::util::JsonValue window_rect(game_develop_autopilot::util::JsonValue::object_tag);
  game_develop_autopilot::util::JsonValue position(game_develop_autopilot::util::JsonValue::object_tag);
  position["x"] = game_develop_autopilot::util::JsonValue(640);
  position["y"] = game_develop_autopilot::util::JsonValue(360);
  window_rect["position"] = std::move(position);
  game_develop_autopilot::util::JsonValue size(game_develop_autopilot::util::JsonValue::object_tag);
  size["x"] = game_develop_autopilot::util::JsonValue(10);
  size["y"] = game_develop_autopilot::util::JsonValue(10);
  window_rect["size"] = std::move(size);
  args["window_rect"] = std::move(window_rect);
  game_develop_autopilot::util::JsonValue result = call("click_game_ui_element", args);
  assert_exact_error(result, "unknown parameter: window_rect");
}

TEST_F(ClickUiCoordsSuite, QueueInputCoordSpaceIllegal) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["type"] = game_develop_autopilot::util::JsonValue("key");
  args["keycode"] = game_develop_autopilot::util::JsonValue("A");
  args["coord_space"] = game_develop_autopilot::util::JsonValue("screen");
  args["action"] = game_develop_autopilot::util::JsonValue("queue");
  game_develop_autopilot::util::JsonValue result = call("game_input", args);
  assert_exact_error(result, "coord_space must be window|viewport");
}

TEST_F(ClickUiCoordsSuite, SequenceInputsCoordSpaceIllegal) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue inputs(game_develop_autopilot::util::JsonValue::array_tag);
  game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
  item["kind"] = game_develop_autopilot::util::JsonValue("key");
  item["keycode"] = game_develop_autopilot::util::JsonValue("A");
  item["at_frame"] = game_develop_autopilot::util::JsonValue(0);
  inputs.PushBack(std::move(item));
  args["inputs"] = std::move(inputs);
  args["coord_space"] = game_develop_autopilot::util::JsonValue("screen");
  args["action"] = game_develop_autopilot::util::JsonValue("sequence");
  game_develop_autopilot::util::JsonValue result = call("game_input", args);
  assert_exact_error(result, "coord_space must be window|viewport");
}

TEST_F(ClickUiCoordsSuite, SequenceInputsAtFrameOverflowInvalid) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue inputs(game_develop_autopilot::util::JsonValue::array_tag);
  game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
  item["kind"] = game_develop_autopilot::util::JsonValue("key");
  item["keycode"] = game_develop_autopilot::util::JsonValue("A");
  item["at_frame"] = game_develop_autopilot::util::JsonValue(int64_t{1} << 62);
  inputs.PushBack(std::move(item));
  args["inputs"] = std::move(inputs);
  args["action"] = game_develop_autopilot::util::JsonValue("sequence");
  game_develop_autopilot::util::JsonValue result = call("game_input", args);
  ASSERT_TRUE(result.Find("error") != nullptr) << result.Dump();
  ASSERT_TRUE(result.Find("error")->IsString()) << result.Dump();
  EXPECT_EQ(result.Find("error")->GetString(),
            "each inputs item requires at_frame between 0 and 909 "
            "(physics frame offset)");
}

} // namespace
