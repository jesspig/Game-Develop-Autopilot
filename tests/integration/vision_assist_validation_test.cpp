#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;

class VisionAssistSuite : public IntegrationHarnessWithAllow {
 public:
  VisionAssistSuite() : IntegrationHarnessWithAllow("write") {}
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

TEST_F(VisionAssistSuite, EditorAnnotateNodesNotArray) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  args["annotate_nodes"] = game_develop_autopilot::util::JsonValue("Player");
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(
      result,
      "invalid parameter: annotate_nodes must be an array");
}

TEST_F(VisionAssistSuite, EditorAnnotateNodesEmpty) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  args["annotate_nodes"] = game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::array_tag);
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(
      result,
      "invalid parameter: annotate_nodes must contain between 1 and 50 entries");
}

TEST_F(VisionAssistSuite, EditorAnnotateNodesEmptyString) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  game_develop_autopilot::util::JsonValue nodes(game_develop_autopilot::util::JsonValue::array_tag);
  nodes.PushBack(game_develop_autopilot::util::JsonValue(""));
  args["annotate_nodes"] = std::move(nodes);
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(
      result,
      "invalid parameter: annotate_nodes must contain non-empty path strings");
}

TEST_F(VisionAssistSuite, EditorAnnotateNodesMaxNotInt) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  game_develop_autopilot::util::JsonValue nodes(game_develop_autopilot::util::JsonValue::array_tag);
  nodes.PushBack(game_develop_autopilot::util::JsonValue("Player"));
  args["annotate_nodes"] = std::move(nodes);
  args["annotate_nodes_max"] = game_develop_autopilot::util::JsonValue("10");
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(result,
                     "invalid parameter: annotate_nodes_max must be an integer");
}

TEST_F(VisionAssistSuite, EditorAnnotateNodesMaxOutOfRange) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  args["annotate_nodes_max"] = game_develop_autopilot::util::JsonValue(0);
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(
      result, "invalid parameter: annotate_nodes_max out of range (1-50): 0");
}

TEST_F(VisionAssistSuite, EditorAnnotateNodesExceedsSelfMax) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  game_develop_autopilot::util::JsonValue nodes(game_develop_autopilot::util::JsonValue::array_tag);
  nodes.PushBack(game_develop_autopilot::util::JsonValue("A"));
  nodes.PushBack(game_develop_autopilot::util::JsonValue("B"));
  args["annotate_nodes"] = std::move(nodes);
  args["annotate_nodes_max"] = game_develop_autopilot::util::JsonValue(1);
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(
      result,
      "invalid parameter: annotate_nodes length exceeds annotate_nodes_max (1)");
}

TEST_F(VisionAssistSuite, EditorDiffImageNotBool) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("editor");
  args["diff_image"] = game_develop_autopilot::util::JsonValue("yes");
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(result, "invalid parameter: diff_image must be a boolean");
}

TEST_F(VisionAssistSuite, GameTargetDiffImageRejected) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["target"] = game_develop_autopilot::util::JsonValue("game");
  args["diff_image"] = game_develop_autopilot::util::JsonValue(true);
  args["diff_against_last"] = game_develop_autopilot::util::JsonValue(true);
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(result,
                     "diff_image is only supported for target='editor'");
}

TEST_F(VisionAssistSuite, GameAnnotateNodesEmpty) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["annotate_nodes"] = game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::array_tag);
  args["target"] = game_develop_autopilot::util::JsonValue("game");
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(result,
      "invalid parameter: annotate_nodes must contain between 1 and 50 entries");
}

TEST_F(VisionAssistSuite, GameAnnotateNodesEmptyString) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue nodes(game_develop_autopilot::util::JsonValue::array_tag);
  nodes.PushBack(game_develop_autopilot::util::JsonValue(""));
  args["annotate_nodes"] = std::move(nodes);
  args["target"] = game_develop_autopilot::util::JsonValue("game");
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(result,
      "invalid parameter: annotate_nodes must contain non-empty path strings");
}

TEST_F(VisionAssistSuite, GameAnnotateNodesMaxZero) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["annotate_nodes_max"] = game_develop_autopilot::util::JsonValue(0);
  args["target"] = game_develop_autopilot::util::JsonValue("game");
  game_develop_autopilot::util::JsonValue result = call("capture_editor_viewport", args);
  assert_exact_error(
      result, "invalid parameter: annotate_nodes_max out of range (1-50): 0");
}

TEST_F(VisionAssistSuite, ReviewUnknownParameter) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["bogus_param"] = game_develop_autopilot::util::JsonValue(1);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result,
                     "unknown parameter: bogus_param");
}

TEST_F(VisionAssistSuite, ReviewBothTargetsSkipped) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["include_editor"] = game_develop_autopilot::util::JsonValue(false);
  args["include_game"] = game_develop_autopilot::util::JsonValue(false);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(
      result, "at least one of include_editor/include_game must be true");
}

TEST_F(VisionAssistSuite, ReviewAnnotateNodesEmpty) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["annotate_nodes"] = game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::array_tag);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result,
                     "annotate_nodes must be an array of 1-50 strings");
}

TEST_F(VisionAssistSuite, ReviewAnnotateNodesEmptyString) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue nodes(game_develop_autopilot::util::JsonValue::array_tag);
  nodes.PushBack(game_develop_autopilot::util::JsonValue(""));
  args["annotate_nodes"] = std::move(nodes);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result,
                     "annotate_nodes must be an array of non-empty strings");
}

TEST_F(VisionAssistSuite, ReviewAnnotateNodesMaxZero) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["annotate_nodes_max"] = game_develop_autopilot::util::JsonValue(0);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(
      result, "annotate_nodes_max must be an integer between 1 and 50");
}

TEST_F(VisionAssistSuite, ReviewNodeViewportInvalid) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["node_viewport"] = game_develop_autopilot::util::JsonValue("side");
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result, "node_viewport must be one of: auto, 2d, 3d");
}

TEST_F(VisionAssistSuite, ReviewMaxDimensionOutOfRange) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["max_dimension"] = game_develop_autopilot::util::JsonValue(32);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result,
                     "max_dimension must be an integer between 64 and 4096");
}

TEST_F(VisionAssistSuite, ReviewScaleOutOfRange) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["scale"] = game_develop_autopilot::util::JsonValue(9);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result, "scale must be an integer between 1 and 8");
}

TEST_F(VisionAssistSuite, ReviewRegionMissingDimensions) {
  game_develop_autopilot::util::JsonValue args = make_args();
  game_develop_autopilot::util::JsonValue region(game_develop_autopilot::util::JsonValue::object_tag);
  region["x"] = game_develop_autopilot::util::JsonValue(0);
  region["y"] = game_develop_autopilot::util::JsonValue(0);
  args["region"] = std::move(region);
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(
      result, "region must be an object with numeric x, y, width and height");
}

TEST_F(VisionAssistSuite, ReviewIncludeEditorNotBool) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["include_editor"] = game_develop_autopilot::util::JsonValue("yes");
  game_develop_autopilot::util::JsonValue result = call("review_scene_visually", args);
  assert_exact_error(result, "invalid parameter: include_editor must be a boolean");
}

} // namespace
