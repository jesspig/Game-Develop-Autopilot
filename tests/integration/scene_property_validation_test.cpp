#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using game_develop_autopilot::util::JsonValue;

class ScenePropertySuite : public IntegrationHarnessWithAllow {
 public:
  ScenePropertySuite() : IntegrationHarnessWithAllow("write") {}
};

class GameSceneTreeWriteSuite : public IntegrationHarnessWithAllow {
 public:
  GameSceneTreeWriteSuite() : IntegrationHarnessWithAllow("game_runtime") {}
};

TEST_F(ScenePropertySuite, CreateSceneNodeUnknownMode) {
  JsonValue args = empty_args();
  args["mode"] = JsonValue("bogus");
  JsonValue result = call("create_scene_node", args);
  expect_error_exact(
      result,
      "invalid parameter: mode must be one of node|scene|spec|bundle|path");
}

TEST_F(ScenePropertySuite, CreateSceneNodeModeWrongType) {
  JsonValue args = empty_args();
  args["mode"] = JsonValue(5);
  JsonValue result = call("create_scene_node", args);
  expect_error_exact(result, "invalid parameter: mode must be a string");
}

TEST_F(ScenePropertySuite, EditSceneNodeMissingPath) {
  JsonValue result = call("edit_scene_node", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, EditSceneNodeMissingAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  JsonValue result = call("edit_scene_node", args);
  expect_error_exact(
      result,
      "missing required parameter: action (one of: rename, reparent, "
      "advance_path, duplicate, reorder, replace)");
}

TEST_F(ScenePropertySuite, EditSceneNodeUnknownAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  args["action"] = JsonValue("bogus");
  JsonValue result = call("edit_scene_node", args);
  expect_error_exact(
      result,
      "invalid parameter: action must be one of "
      "rename|reparent|advance_path|duplicate|reorder|replace");
}

TEST_F(ScenePropertySuite, DeleteSceneNodeRequiresConfirm) {
  JsonValue result = call("delete_scene_node", empty_args());
  expect_confirmation_required(result, "risk_ack_required");
}

TEST_F(ScenePropertySuite, DeleteSceneNodeWithConfirmMissingPath) {
  JsonValue result = call("delete_scene_node", with_confirm(empty_args()));
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, PackSceneMissingNodePath) {
  JsonValue result = call("pack_scene", empty_args());
  expect_error_exact(result, "missing required parameter: node_path");
}

TEST_F(ScenePropertySuite, PackSceneMissingDestPath) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("Player");
  JsonValue result = call("pack_scene", args);
  expect_error_exact(result, "missing required parameter: dest_path");
}

TEST_F(ScenePropertySuite, GetSceneTreeUnknownParameter) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  JsonValue result = call("get_scene_tree", args);
  expect_error_exact(result, "unknown parameter: bogus_param");
}

TEST_F(ScenePropertySuite, GetSceneTreeMaxDepthWrongType) {
  JsonValue args = empty_args();
  args["max_depth"] = JsonValue("deep");
  JsonValue result = call("get_scene_tree", args);
  expect_error_exact(result, "invalid parameter: max_depth must be an integer");
}

TEST_F(ScenePropertySuite, SceneCameraMissingCameraPath) {
  JsonValue result = call("scene_camera", empty_args());
  expect_error_exact(result, "missing required parameter: camera_path");
}

TEST_F(ScenePropertySuite, SceneCameraMissingAction) {
  JsonValue args = empty_args();
  args["camera_path"] = JsonValue("MainCamera");
  JsonValue result = call("scene_camera", args);
  expect_error_exact(
      result,
      "missing required parameter: action (one of: focus, set_params, "
      "project, unproject, project_ray, behind)");
}

TEST_F(ScenePropertySuite, GetCameraViewRectMissingCameraPath) {
  JsonValue result = call("get_camera_view_rect", empty_args());
  expect_error_exact(result, "missing required parameter: camera_path");
}

TEST_F(GameSceneTreeWriteSuite, GameSceneTreeRequiresConfirm) {
  JsonValue result = call("game_scene_tree", empty_args());
  expect_confirmation_required(result, "risk_ack_required");
}

TEST_F(GameSceneTreeWriteSuite, GameSceneTreeWithConfirmMissingAction) {
  JsonValue result = call("game_scene_tree", with_confirm(empty_args()));
  expect_error_exact(
      result,
      "missing required parameter: action (one of: call_group, create_timer, "
      "get_nodes_in_group, is_paused, notify_group, reload_current_scene, "
      "set_debug_collisions_hint, set_pause)");
}

TEST_F(GameSceneTreeWriteSuite, GameSceneTreeCallGroupMissingGroupName) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("call_group");
  JsonValue result = call("game_scene_tree", with_confirm(args));
  expect_error_exact(
      result, "missing required parameter for action 'call_group': group_name");
}

TEST_F(GameSceneTreeWriteSuite, GameSceneTreeUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("game_scene_tree", with_confirm(args));
  expect_error_exact(
      result,
      "invalid parameter: action must be one of "
      "call_group|create_timer|get_nodes_in_group|is_paused|notify_group|"
      "reload_current_scene|set_debug_collisions_hint|set_pause");
}

TEST_F(ScenePropertySuite, PropertyGetMissingPath) {
  JsonValue result = call("property_get", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, PropertyGetMissingProperty) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  JsonValue result = call("property_get", args);
  expect_error_exact(result, "missing required parameter: property");
}

TEST_F(ScenePropertySuite, PropertySetMissingPath) {
  JsonValue result = call("property_set", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, PropertySetMissingProperty) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  JsonValue result = call("property_set", args);
  expect_error_exact(result, "missing required parameter: property");
}

TEST_F(ScenePropertySuite, PropertySetMissingValue) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  args["property"] = JsonValue("visible");
  JsonValue result = call("property_set", args);
  expect_error_exact(result, "missing required parameter: value");
}

TEST_F(ScenePropertySuite, PropertySetMutuallyExclusiveForms) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  args["property"] = JsonValue("visible");
  JsonValue properties(JsonValue::object_tag);
  properties["visible"] = JsonValue(false);
  args["properties"] = std::move(properties);
  JsonValue result = call("property_set", args);
  expect_error_exact(
      result,
      "property/value and properties are mutually exclusive — pass exactly one form");
}

TEST_F(ScenePropertySuite, PropertySetAtomicWrongType) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  args["atomic"] = JsonValue("yes");
  JsonValue result = call("property_set", args);
  expect_error_exact(result, "invalid parameter: atomic must be a boolean");
}

TEST_F(ScenePropertySuite, PropertyGetListMissingPath) {
  JsonValue result = call("property_get_list", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, SignalConnectMissingSourcePath) {
  JsonValue result = call("signal_connect", empty_args());
  expect_error_exact(result, "missing required parameter: source_path");
}

TEST_F(ScenePropertySuite, SignalConnectMissingSignal) {
  JsonValue args = empty_args();
  args["source_path"] = JsonValue("Player");
  JsonValue result = call("signal_connect", args);
  expect_error_exact(result, "missing required parameter: signal");
}

TEST_F(ScenePropertySuite, SignalDisconnectMissingSourcePath) {
  JsonValue result = call("signal_disconnect", empty_args());
  expect_error_exact(result, "missing required parameter: source_path");
}

TEST_F(ScenePropertySuite, SetNodeTransformMissingPath) {
  JsonValue result = call("set_node_transform", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, SetNodeTransformNoComponents) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  JsonValue result = call("set_node_transform", args);
  expect_error_exact(
      result, "set_node_transform requires at least one of: position, rotation, scale");
}

TEST_F(ScenePropertySuite, SetNodeTransformInvalidSpace) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("Player");
  args["space"] = JsonValue("sideways");
  JsonValue result = call("set_node_transform", args);
  expect_error_exact(result, "space must be \"local\" or \"global\"");
}

TEST_F(ScenePropertySuite, GetThemeInfoMissingPath) {
  JsonValue result = call("get_theme_info", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, UpdateThemeMissingPath) {
  JsonValue result = call("update_theme", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScenePropertySuite, UpdateThemeMissingAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://themes/main.tres");
  JsonValue result = call("update_theme", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(ScenePropertySuite, UpdateThemeUnknownAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://themes/main.tres");
  args["action"] = JsonValue("bogus");
  JsonValue result = call("update_theme", args);
  expect_error_exact(result,
                     "invalid parameter: action must be one of create|bundle");
}

TEST_F(ScenePropertySuite, UpdateControlLayoutMissingAction) {
  JsonValue result = call("update_control_layout", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(ScenePropertySuite, UpdateControlLayoutUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("update_control_layout", args);
  expect_error_exact(result,
                     "invalid parameter: action must be one of apply|layout");
}

} // namespace

