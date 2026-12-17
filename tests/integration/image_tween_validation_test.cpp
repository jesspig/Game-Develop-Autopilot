#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class ImageTweenSuite : public IntegrationHarnessWithAllow {
 public:
  ImageTweenSuite() : IntegrationHarnessWithAllow("write") {}
};

class GameTweenSuite : public IntegrationHarnessWithAllow {
 public:
  GameTweenSuite() : IntegrationHarnessWithAllow("game_runtime") {}
};

TEST_F(ImageTweenSuite, ImageEditMissingAction) {
  JsonValue result = call("image_edit", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(ImageTweenSuite, ImageEditCreateMissingWidth) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  JsonValue result = call("image_edit", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter for action 'create': width");
}

TEST_F(ImageTweenSuite, ImageEditCreateWidthOutOfRange) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  args["width"] = JsonValue(0);
  args["height"] = JsonValue(8);
  JsonValue result = call("image_edit", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: width must be between 1 and 4096");
}

TEST_F(ImageTweenSuite, ImageEditCreateUnknownFormat) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  args["width"] = JsonValue(8);
  args["height"] = JsonValue(8);
  args["format"] = JsonValue("bogus");
  JsonValue result = call("image_edit", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: format 'bogus' is not a known image format");
}

TEST_F(ImageTweenSuite, ImageEditLoadMissingPath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("load");
  JsonValue result = call("image_edit", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter for action 'load': path");
}

TEST_F(ImageTweenSuite, ImagePixelMissingImage) {
  JsonValue result = call("image_pixel", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: image");
}

TEST_F(ImageTweenSuite, ImagePixelMissingAction) {
  JsonValue args = empty_args();
  args["image"] = JsonValue(JsonValue::object_tag);
  JsonValue result = call("image_pixel", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(ImageTweenSuite, ImageSaveMissingImage) {
  JsonValue result = call("image_save", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: image");
}

TEST_F(ImageTweenSuite, ImageSaveMissingAction) {
  JsonValue args = empty_args();
  args["image"] = JsonValue(JsonValue::object_tag);
  args["path"] = JsonValue("res://generated.png");
  JsonValue result = call("image_save", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(ImageTweenSuite, TextureGenMissingAction) {
  JsonValue result = call("texture_gen", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action");
}

TEST_F(ImageTweenSuite, TextureGenNoiseWidthOutOfRange) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("noise");
  args["width"] = JsonValue(0);
  JsonValue result = call("texture_gen", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: width must be between 1 and 4096");
}

TEST_F(ImageTweenSuite, TextureGenGradientWidthOutOfRange) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("gradient");
  args["width"] = JsonValue(5000);
  JsonValue result = call("texture_gen", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: width must be between 1 and 4096");
}

TEST_F(ImageTweenSuite, TextureGenUnknownParameter) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  JsonValue result = call("texture_gen", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "unknown parameter: bogus_param");
}

TEST_F(ImageTweenSuite, TweenEditorPropertyMissingPath) {
  JsonValue result = call("tween_editor_property", empty_args());
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing required parameter: path (non-empty node path in the "
      "edited scene)");
}

TEST_F(ImageTweenSuite, TweenEditorPropertyMissingProperty) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player/Sprite2D");
  JsonValue result = call("tween_editor_property", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing required parameter: property (non-empty property name, "
      "e.g. position)");
}

TEST_F(ImageTweenSuite, TweenEditorPropertyTransOutOfRange) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player/Sprite2D");
  args["trans"] = JsonValue(99);
  JsonValue result = call("tween_editor_property", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "trans must be an integer between 0 and 10 (0=linear, 1=sine, "
      "2=quint, 3=quart, 4=quad, 5=expo, 6=elastic, 7=cubic, 8=circ, "
      "9=bounce, 10=back)");
}

TEST_F(GameTweenSuite, GameTweenRequiresConfirm) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  args["node_path"] = JsonValue("/root/Main/Player");
  JsonValue result = call("game_tween", args);
  IntegrationHarnessWithAllow::expect_confirmation_required(
      result, "risk_ack_required");
}

TEST_F(GameTweenSuite, GameTweenConfirmMissingAction) {
  JsonValue result = call("game_tween", with_confirm(empty_args()));
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "missing required parameter: action (create|control)");
}

TEST_F(GameTweenSuite, GameTweenCreateMissingNodePath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  JsonValue result = call("game_tween", with_confirm(args));
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing required parameter: node_path (non-empty node path in "
      "the running game)");
}

TEST_F(GameTweenSuite, GameTweenCreateTransOutOfRange) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  args["node_path"] = JsonValue("/root/Main/Player");
  args["property"] = JsonValue("position");
  args["target_value"] = JsonValue(JsonValue::object_tag);
  args["duration"] = JsonValue(1);
  args["trans"] = JsonValue(99);
  JsonValue result = call("game_tween", with_confirm(args));
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "trans must be an integer between 0 and 10 (0=linear, 1=sine, "
      "2=quint, 3=quart, 4=quad, 5=expo, 6=elastic, 7=cubic, 8=circ, "
      "9=bounce, 10=back)");
}

TEST_F(GameTweenSuite, GameTweenCallbackMissingCallbackMethod) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("callback");
  args["node_path"] = JsonValue("/root/Main/Player");
  JsonValue result = call("game_tween", with_confirm(args));
  IntegrationHarnessWithAllow::expect_error_exact(
      result,
      "missing required parameter: callback_method (non-empty method "
      "name on node_path)");
}

TEST_F(GameTweenSuite, GameTweenControlInvalidAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("control");
  args["tween_id"] = JsonValue(1);
  args["tween_action"] = JsonValue("bogus");
  JsonValue result = call("game_tween", with_confirm(args));
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid action: expected play|pause|stop|kill");
}

TEST_F(GameTweenSuite, GetGameTweenListTimeoutOutOfRange) {
  JsonValue args = empty_args();
  args["timeout_ms"] = JsonValue(0);
  JsonValue result = call("get_game_tween_list", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "timeout_ms must be an integer between 1 and 25000");
}

TEST_F(GameTweenSuite, GetGameTweenListWaitReadyWrongType) {
  JsonValue args = empty_args();
  args["wait_ready"] = JsonValue("yes");
  JsonValue result = call("get_game_tween_list", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "invalid parameter: wait_ready must be a boolean");
}

TEST_F(GameTweenSuite, GetGameTweenListUnknownParameter) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  JsonValue result = call("get_game_tween_list", args);
  IntegrationHarnessWithAllow::expect_error_exact(
      result, "unknown parameter: bogus_param");
}

} // namespace
