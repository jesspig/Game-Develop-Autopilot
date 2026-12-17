#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using game_develop_autopilot::util::JsonValue;

class EditorWritePathSuite : public IntegrationHarnessWithAllow {
 public:
  EditorWritePathSuite() : IntegrationHarnessWithAllow("write") {}
};

class EditorProcessSuite : public IntegrationHarnessWithAllow {
 public:
  EditorProcessSuite() : IntegrationHarnessWithAllow("process") {}
};

TEST_F(EditorWritePathSuite, GetEditorStateMissingAction) {
  JsonValue result = call("get_editor_state", empty_args());
  expect_error_exact(result,
                     "missing required parameter: action "
                     "(selection|root|open|unsaved|playing|info)");
}

TEST_F(EditorWritePathSuite, GetEditorUiMissingAction) {
  JsonValue result = call("get_editor_ui", empty_args());
  expect_error_exact(result,
                     "missing required parameter: action "
                     "(elements|hit|geometry|scene_tree_items)");
}

TEST_F(EditorWritePathSuite, GetEditorUiUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("get_editor_ui", args);
  expect_error_exact(
      result,
      "invalid parameter: action must be one of "
      "elements|hit|geometry|scene_tree_items");
}

TEST_F(EditorWritePathSuite, GetEditorFilesMissingAction) {
  JsonValue result = call("get_editor_files", empty_args());
  expect_error_exact(result,
                     "missing required parameter: action (tree|status|scan)");
}

TEST_F(EditorWritePathSuite, GetEditorFilesUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("get_editor_files", args);
  expect_error_exact(result,
                     "invalid parameter: action must be one of tree|status|scan");
}

TEST_F(EditorWritePathSuite, EditorSceneControlMissingAction) {
  JsonValue result = call("editor_scene_control", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action (create|open|close|reload|play|stop)");
}

TEST_F(EditorWritePathSuite, EditorSceneControlUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("editor_scene_control", args);
  expect_error_exact(
      result,
      "invalid parameter: action must be one of "
      "create|open|close|reload|play|stop");
}

TEST_F(EditorWritePathSuite, SaveEditorSceneUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("save_editor_scene", args);
  expect_error_exact(
      result, "invalid parameter: action must be one of save|save_as|save_all");
}

TEST_F(EditorWritePathSuite, EditorSelectionSetMissingAction) {
  JsonValue result = call("editor_selection_set", empty_args());
  expect_error_exact(result,
                     "missing required parameter: action (set|select_tree)");
}

TEST_F(EditorWritePathSuite, EditorUndoMissingAction) {
  JsonValue result = call("editor_undo", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action "
      "(create|add_do|add_undo|commit|undo|redo|history|clear)");
}

TEST_F(EditorWritePathSuite, EditorUndoSideMismatch) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("add_do");
  args["side"] = JsonValue("undo");
  JsonValue result = call("editor_undo", args);
  expect_error_exact(result, "side 'undo' does not match action 'add_do'");
}

TEST_F(EditorWritePathSuite, ScriptEditorMissingAction) {
  JsonValue result = call("script_editor", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action "
      "(open|goto|list_open|current|unsaved|save_all|reload_open|close)");
}

TEST_F(EditorWritePathSuite, EditorSessionMissingAction) {
  JsonValue result = call("editor_session", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action (get|mark_unsaved|play_main|play_custom)");
}

TEST_F(EditorWritePathSuite, EditorInspectMissingAction) {
  JsonValue result = call("editor_inspect", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action "
      "(inspect_object|edit_resource|edit_node|selected_path|expand_all|collapse_all)");
}

TEST_F(EditorWritePathSuite, EditorFilesMissingAction) {
  JsonValue result = call("editor_files", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action "
      "(select|selected_paths|current_path|current_dir|navigate|file_meta)");
}

TEST_F(EditorWritePathSuite, EditorInfoMissingAction) {
  JsonValue result = call("editor_info", empty_args());
  expect_error_exact(
      result,
      "missing required parameter: action "
      "(theme|scale|language|paths|multi_window|distraction_free|toast)");
}

TEST_F(EditorWritePathSuite, EditorUiActionMissingAction) {
  JsonValue result = call("editor_ui_action", empty_args());
  expect_error_exact(result,
                     "missing required parameter: action (click|type|shortcut)");
}

TEST_F(EditorWritePathSuite, EditorUiActionUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("editor_ui_action", args);
  expect_error_exact(
      result, "invalid parameter: action must be one of click|type|shortcut");
}

TEST_F(EditorWritePathSuite, EditorConfigMissingAction) {
  JsonValue result = call("editor_config", empty_args());
  expect_error_exact(result,
                     "missing required parameter: action (main_scene|plugin_enable)");
}

TEST_F(EditorProcessSuite, BuildCsharpAssemblyRequiresConfirm) {
  JsonValue result = call("build_csharp_assembly", empty_args());
  expect_confirmation_required(result, "risk_ack_required");
}

TEST_F(EditorProcessSuite, BuildCsharpAssemblyTimeoutWithoutWait) {
  JsonValue args = empty_args();
  args["timeout_ms"] = JsonValue(100);
  JsonValue result = call("build_csharp_assembly", with_confirm(args));
  expect_error_exact(result, "timeout_ms only applies when wait=true");
}

TEST_F(EditorProcessSuite, BuildCsharpAssemblyTimeoutOutOfRange) {
  JsonValue args = empty_args();
  args["wait"] = JsonValue(true);
  args["timeout_ms"] = JsonValue(0);
  JsonValue result = call("build_csharp_assembly", with_confirm(args));
  expect_error_exact(result,
                     "timeout_ms must be an integer between 1 and 25000");
}

TEST_F(EditorProcessSuite, DotnetEnvironmentRequiresConfirm) {
  JsonValue result = call("dotnet_environment", empty_args());
  expect_confirmation_required(result, "risk_ack_required");
}

TEST_F(EditorWritePathSuite, ResourceLoadMissingPath) {
  JsonValue result = call("resource_load", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(EditorWritePathSuite, ResourceLoadMissingAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://a.tres");
  JsonValue result = call("resource_load", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceQueryMissingAction) {
  JsonValue result = call("resource_query", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceQueryUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("resource_query", args);
  expect_error_exact(
      result,
      "invalid parameter: action must be one of "
      "type|exists|types|extensions|dir|uid|deps|references|property|curve_baked");
}

TEST_F(EditorWritePathSuite, ResourceCreateMissingAction) {
  JsonValue result = call("resource_create", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceCreateMissingType) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("create");
  JsonValue result = call("resource_create", args);
  expect_error_exact(
      result, "missing required parameter for action 'create': type");
}

TEST_F(EditorWritePathSuite, ResourceMeshMissingMeshRef) {
  JsonValue result = call("resource_mesh", empty_args());
  expect_error_exact(result, "missing required parameter: mesh_ref");
}

TEST_F(EditorWritePathSuite, ResourceMeshMissingAction) {
  JsonValue args = empty_args();
  JsonValue mesh_ref(JsonValue::object_tag);
  mesh_ref["path"] = JsonValue("res://crate.tres");
  args["mesh_ref"] = std::move(mesh_ref);
  args["surface_idx"] = JsonValue(0);
  args["material_path"] = JsonValue("res://m.tres");
  JsonValue result = call("resource_mesh", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceMeshActionMissingMeshRef) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("surface_material");
  args["surface_idx"] = JsonValue(0);
  args["material_path"] = JsonValue("res://m.tres");
  JsonValue result = call("resource_mesh", args);
  expect_error_exact(result, "missing required parameter: mesh_ref");
}

TEST_F(EditorWritePathSuite, ResourcePropertyMissingProperty) {
  JsonValue result = call("resource_property", empty_args());
  expect_error_exact(result, "missing required parameter: property");
}

TEST_F(EditorWritePathSuite, ResourcePropertyMissingAction) {
  JsonValue args = empty_args();
  args["property"] = JsonValue("resource_name");
  JsonValue result = call("resource_property", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourcePropertySetMissingValue) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("set");
  args["property"] = JsonValue("resource_name");
  JsonValue result = call("resource_property", args);
  expect_error_exact(
      result, "missing required parameter for action 'set': value");
}

TEST_F(EditorWritePathSuite, ResourceFileMissingPath) {
  JsonValue result = call("resource_file", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(EditorWritePathSuite, ResourceFileMissingAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://a.txt");
  JsonValue result = call("resource_file", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceFileCopyMissingDestPath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("copy");
  args["path"] = JsonValue("res://a.txt");
  JsonValue result = call("resource_file", args);
  expect_error_exact(
      result, "missing required parameter for action 'copy': dest_path");
}

TEST_F(EditorWritePathSuite, ResourceSaveMissingPath) {
  JsonValue result = call("resource_save", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(EditorWritePathSuite, ResourceSaveMissingAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://a.tres");
  JsonValue result = call("resource_save", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceUidSetMissingPath) {
  JsonValue result = call("resource_uid_set", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(EditorWritePathSuite, ResourceUidSetMissingAction) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://a.tres");
  JsonValue result = call("resource_uid_set", args);
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceImportMissingAction) {
  JsonValue result = call("resource_import", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(EditorWritePathSuite, ResourceImportReimportMissingPathOrFiles) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("reimport");
  JsonValue result = call("resource_import", args);
  expect_error_exact(
      result, "missing required parameter for action 'reimport': path or files");
}

TEST_F(EditorWritePathSuite, AssignMeshToInstanceMissingNodePath) {
  JsonValue result = call("assign_mesh_to_instance", empty_args());
  expect_error_exact(result, "missing required parameter: node_path");
}

TEST_F(EditorWritePathSuite, AssignMeshToInstanceMissingMeshRef) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("Level/Enemy");
  JsonValue result = call("assign_mesh_to_instance", args);
  expect_error_exact(result, "missing required parameter: mesh_ref");
}

} // namespace

