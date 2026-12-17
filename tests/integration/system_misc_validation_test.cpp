#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class SystemMiscSuite : public IntegrationHarnessWithAllow {
 public:
  SystemMiscSuite() : IntegrationHarnessWithAllow("code_execute") {}
};

TEST_F(SystemMiscSuite, AnalyzeProjectMissingAction) {
  expect_error_exact(call("analyze_project", empty_args()), "missing required parameter: action (one of: validate_scene, unused_resources, signal_flow)");
}
TEST_F(SystemMiscSuite, AnalyzeProjectUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("analyze_project", args), "invalid parameter: action must be one of validate_scene|unused_resources|signal_flow");
}
TEST_F(SystemMiscSuite, AnalyzeProjectValidateSceneMissingPath) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("validate_scene");
  expect_error_exact(call("analyze_project", args), "missing required parameter: path (res:// scene file, e.g. \"res://levels/level_01.tscn\")");
}
TEST_F(SystemMiscSuite, ApiCallMissingLocator) {
  expect_error_exact(call("api_call", empty_args()), "missing required parameter: locator");
}
TEST_F(SystemMiscSuite, ApiCallLocatorWrongType) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue(1);
  expect_error_exact(call("api_call", args), "invalid parameter: locator must be a string");
}
TEST_F(SystemMiscSuite, ApiCallUnknownParam) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("api_call", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, ApiListMissingLocator) {
  expect_error_exact(call("api_list", empty_args()), "missing required parameter: locator");
}
TEST_F(SystemMiscSuite, ApiListLocatorWrongType) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue(1);
  expect_error_exact(call("api_list", args), "invalid parameter: locator must be a string");
}
TEST_F(SystemMiscSuite, ApiListUnknownParam) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("api_list", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, ApiCallUnknownSingleton) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("singleton:NoSuchSingletonXYZ");
  const JsonValue result = call("api_call", args);
  const auto *error = result.Find("error");
  ASSERT_NE(error, nullptr) << result.Dump();
  ASSERT_TRUE(error->IsString()) << result.Dump();
  const std::string text = error->GetString();
  EXPECT_TRUE(text == "engine singleton unavailable" ||
              text == "singleton not found: NoSuchSingletonXYZ")
      << text;
}
TEST_F(SystemMiscSuite, ApiCallUnsupportedLocator) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("bogus:thing");
  expect_error_exact(call("api_call", args), "unsupported locator: bogus:thing");
}
TEST_F(SystemMiscSuite, ApiCallResourceLocatorUnsupported) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("resource:res://thing.tres");
  expect_error_exact(call("api_call", args), "unsupported locator: resource:res://thing.tres");
}
TEST_F(SystemMiscSuite, ApiCallSceneLocatorFailureIsStructured) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("scene:NoSuchNodeXYZ");
  const JsonValue result = call("api_call", args);
  const auto *error = result.Find("error");
  ASSERT_NE(error, nullptr) << result.Dump();
  ASSERT_TRUE(error->IsString()) << result.Dump();
  const std::string text = error->GetString();
  EXPECT_TRUE(text == "engine singleton unavailable" || text == "no edited scene root" ||
              text == "node not found: NoSuchNodeXYZ")
      << text;
}
TEST_F(SystemMiscSuite, ApiListUnknownSingleton) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("singleton:NoSuchSingletonXYZ");
  const JsonValue result = call("api_list", args);
  const auto *error = result.Find("error");
  ASSERT_NE(error, nullptr) << result.Dump();
  ASSERT_TRUE(error->IsString()) << result.Dump();
  const std::string text = error->GetString();
  EXPECT_TRUE(text == "engine singleton unavailable" ||
              text == "singleton not found: NoSuchSingletonXYZ")
      << text;
}
TEST_F(SystemMiscSuite, ApiListUnsupportedLocator) {
  JsonValue args = empty_args();
  args["locator"] = JsonValue("bogus:thing");
  expect_error_exact(call("api_list", args), "unsupported locator: bogus:thing");
}
TEST_F(SystemMiscSuite, ApiCallTypeHintPassesValidation) {
  JsonValue args = empty_args();
  args["type_hint"] = JsonValue("Vector2");
  expect_error_exact(call("api_call", args), "missing required parameter: locator");
}
TEST_F(SystemMiscSuite, CsharpMemberRequiresConfirm) {
  expect_confirmation_required(call("csharp_member", empty_args()), "risk_ack_required");
}
TEST_F(SystemMiscSuite, CsharpMemberMissingActionWithConfirm) {
  expect_error_exact(call("csharp_member", with_confirm(empty_args())), "missing required parameter: action");
}
TEST_F(SystemMiscSuite, CsharpMemberUnknownActionWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("csharp_member", args), "invalid parameter: action must be one of get|set|call|list");
}
TEST_F(SystemMiscSuite, CsharpMemberUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("csharp_member", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, CsharpEventRequiresConfirm) {
  expect_confirmation_required(call("csharp_event", empty_args()), "risk_ack_required");
}
TEST_F(SystemMiscSuite, CsharpEventMissingActionWithConfirm) {
  expect_error_exact(call("csharp_event", with_confirm(empty_args())), "missing required parameter: action");
}
TEST_F(SystemMiscSuite, CsharpEventUnknownActionWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("csharp_event", args), "invalid parameter: action must be one of subscribe|unsubscribe");
}
TEST_F(SystemMiscSuite, CsharpEventUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("csharp_event", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, PrintDebugLogMissingMessage) {
  expect_error_exact(call("print_debug_log", empty_args()), "missing required parameter: message");
}
TEST_F(SystemMiscSuite, PrintDebugLogMessageWrongType) {
  JsonValue args = empty_args();
  args["message"] = JsonValue(1);
  expect_error_exact(call("print_debug_log", args), "invalid parameter: message must be a string");
}
TEST_F(SystemMiscSuite, PrintDebugLogUnknownParam) {
  JsonValue args = empty_args();
  args["message"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("print_debug_log", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, GetDebugStackIncludeVariablesWrongType) {
  JsonValue args = empty_args();
  args["include_variables"] = JsonValue("x");
  expect_error_exact(call("get_debug_stack", args), "invalid parameter: include_variables must be a boolean");
}
TEST_F(SystemMiscSuite, GetDebugStackUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_debug_stack", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, SetDebugPhysicsFpsMissingFps) {
  expect_error_exact(call("set_debug_physics_fps", empty_args()), "missing required parameter: fps");
}
TEST_F(SystemMiscSuite, SetDebugPhysicsFpsFpsWrongType) {
  JsonValue args = empty_args();
  args["fps"] = JsonValue("x");
  expect_error_exact(call("set_debug_physics_fps", args), "invalid parameter: fps must be a number");
}
TEST_F(SystemMiscSuite, SetDebugPhysicsFpsUnknownParam) {
  JsonValue args = empty_args();
  args["fps"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_debug_physics_fps", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, SetDebugVisualsMissingEnabled) {
  expect_error_exact(call("set_debug_visuals", empty_args()), "missing required parameter: enabled");
}
TEST_F(SystemMiscSuite, SetDebugVisualsEnabledWrongType) {
  JsonValue args = empty_args();
  args["enabled"] = JsonValue("x");
  expect_error_exact(call("set_debug_visuals", args), "invalid parameter: enabled must be a boolean");
}
TEST_F(SystemMiscSuite, SetDebugVisualsUnknownParam) {
  JsonValue args = empty_args();
  args["enabled"] = JsonValue(true);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_debug_visuals", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, GetDebugInfoMissingAction) {
  expect_error_exact(call("get_debug_info", empty_args()), "missing required parameter: action");
}
TEST_F(SystemMiscSuite, GetDebugInfoUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("get_debug_info", args), "invalid parameter: action must be one of monitors|catalog|custom|object|node|memory");
}
TEST_F(SystemMiscSuite, GetDebugInfoUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_debug_info", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, RemoveDebugCustomMonitorRequiresConfirm) {
  expect_confirmation_required(call("remove_debug_custom_monitor", empty_args()), "risk_ack_required");
}
TEST_F(SystemMiscSuite, RemoveDebugCustomMonitorMissingIdWithConfirm) {
  expect_error_exact(call("remove_debug_custom_monitor", with_confirm(empty_args())), "missing required parameter: id");
}
TEST_F(SystemMiscSuite, RemoveDebugCustomMonitorIdWrongTypeWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["id"] = JsonValue(1);
  expect_error_exact(call("remove_debug_custom_monitor", args), "invalid parameter: id must be a string");
}
TEST_F(SystemMiscSuite, RemoveDebugCustomMonitorUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["id"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("remove_debug_custom_monitor", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, GetDebuggerStreamMissingAction) {
  expect_error_exact(call("get_debugger_stream", empty_args()), "missing required parameter: action");
}
TEST_F(SystemMiscSuite, GetDebuggerStreamSourceWrongType) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("log");
  args["source"] = JsonValue(1);
  expect_error_exact(call("get_debugger_stream", args), "invalid parameter: source must be a string");
}
TEST_F(SystemMiscSuite, GetDebuggerStreamInvalidSource) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("log");
  args["source"] = JsonValue("bogus");
  expect_error_exact(call("get_debugger_stream", args), "invalid source 'bogus': expected editor, game or plugin");
}
TEST_F(SystemMiscSuite, GetDebuggerStreamUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_debugger_stream", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, DebuggerBreakpointsMissingAction) {
  expect_error_exact(call("debugger_breakpoints", empty_args()), "missing required parameter: action");
}
TEST_F(SystemMiscSuite, DebuggerBreakpointsUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("debugger_breakpoints", args), "invalid parameter: action must be one of list|set|clear");
}
TEST_F(SystemMiscSuite, DebuggerBreakpointsUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("debugger_breakpoints", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, GetPluginLogLimitWrongType) {
  JsonValue args = empty_args();
  args["limit"] = JsonValue("x");
  expect_error_exact(call("get_plugin_log", args), "invalid parameter: limit must be an integer");
}
TEST_F(SystemMiscSuite, GetPluginLogLevelWrongType) {
  JsonValue args = empty_args();
  args["level"] = JsonValue(1);
  expect_error_exact(call("get_plugin_log", args), "invalid parameter: level must be a string");
}
TEST_F(SystemMiscSuite, GetPluginLogInvalidLevel) {
  JsonValue args = empty_args();
  args["level"] = JsonValue("bogus");
  expect_error_exact(call("get_plugin_log", args), "invalid level 'bogus': expected one of debug, info, warning, error");
}
TEST_F(SystemMiscSuite, GetPluginLogUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_plugin_log", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, GetDebuggerSceneTreeEmptyArgsReturnsResult) {
  JsonValue result = call("get_debugger_scene_tree", empty_args());
  const JsonValue *v = result.Find("result");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsString()) << result.Dump();
}
TEST_F(SystemMiscSuite, GetDocsClassMissingClass) {
  expect_error_exact(call("get_docs_class", empty_args()), "missing required parameter: class");
}
TEST_F(SystemMiscSuite, GetDocsClassQueryWrongType) {
  JsonValue args = empty_args();
  args["query"] = JsonValue(1);
  expect_error_exact(call("get_docs_class", args), "invalid parameter: query must be a string");
}
TEST_F(SystemMiscSuite, GetDocsClassClassQueryConflict) {
  JsonValue args = empty_args();
  args["class"] = JsonValue("Node");
  args["query"] = JsonValue("x");
  expect_error_exact(call("get_docs_class", args), "class and query are mutually exclusive: pass class to read one class or query to search class names");
}
TEST_F(SystemMiscSuite, GetDocsClassUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_docs_class", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, CreateGridmapNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("create_gridmap", args), "invalid parameter: name must be a string");
}
TEST_F(SystemMiscSuite, CreateGridmapInvalidCellSize) {
  JsonValue args = empty_args();
  JsonValue cell_size(JsonValue::object_tag);
  cell_size["x"] = JsonValue(0);
  cell_size["y"] = JsonValue(1);
  cell_size["z"] = JsonValue(1);
  args["cell_size"] = cell_size;
  expect_error_exact(call("create_gridmap", args), "invalid cell_size: x, y and z must all be > 0");
}
TEST_F(SystemMiscSuite, CreateGridmapUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_gridmap", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, CreateMeshlibraryItemMissingLibrary) {
  expect_error_exact(call("create_meshlibrary_item", empty_args()), "missing required parameter: library");
}
TEST_F(SystemMiscSuite, CreateMeshlibraryItemMissingItemId) {
  JsonValue args = empty_args();
  args["library"] = JsonValue("x");
  expect_error_exact(call("create_meshlibrary_item", args), "missing required parameter: item_id");
}
TEST_F(SystemMiscSuite, CreateMeshlibraryItemMissingMesh) {
  JsonValue args = empty_args();
  args["library"] = JsonValue("x");
  args["item_id"] = JsonValue(1);
  expect_error_exact(call("create_meshlibrary_item", args), "missing required parameter: mesh");
}
TEST_F(SystemMiscSuite, CreateMeshlibraryItemLibraryWrongType) {
  JsonValue args = empty_args();
  args["library"] = JsonValue(1);
  expect_error_exact(call("create_meshlibrary_item", args), "invalid parameter: library must be a string");
}
TEST_F(SystemMiscSuite, CreateMeshlibraryItemUnknownParam) {
  JsonValue args = empty_args();
  args["library"] = JsonValue("x");
  args["item_id"] = JsonValue(1);
  args["mesh"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_meshlibrary_item", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, SetGridmapCellsMissingNodePath) {
  expect_error_exact(call("set_gridmap_cells", empty_args()), "missing required parameter: node_path");
}
TEST_F(SystemMiscSuite, SetGridmapCellsMissingFrom) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  expect_error_exact(call("set_gridmap_cells", args), "missing required parameter: from");
}
TEST_F(SystemMiscSuite, SetGridmapCellsMissingTo) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["from"] = JsonValue(JsonValue::object_tag);
  expect_error_exact(call("set_gridmap_cells", args), "missing required parameter: to");
}
TEST_F(SystemMiscSuite, SetGridmapCellsNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("set_gridmap_cells", args), "invalid parameter: node_path must be a string");
}
TEST_F(SystemMiscSuite, SetGridmapCellsUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["from"] = JsonValue(JsonValue::object_tag);
  args["to"] = JsonValue(JsonValue::object_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_gridmap_cells", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, GetGridmapUsedCellsMissingNodePath) {
  expect_error_exact(call("get_gridmap_used_cells", empty_args()), "missing required parameter: node_path");
}
TEST_F(SystemMiscSuite, GetGridmapUsedCellsNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("get_gridmap_used_cells", args), "invalid parameter: node_path must be a string");
}
TEST_F(SystemMiscSuite, GetGridmapUsedCellsUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_gridmap_used_cells", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, NodeGroupMissingNodePath) {
  expect_error_exact(call("node_group", empty_args()), "missing required parameter: node_path");
}
TEST_F(SystemMiscSuite, NodeGroupMissingGroupName) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  expect_error_exact(call("node_group", args), "missing required parameter: group_name");
}
TEST_F(SystemMiscSuite, NodeGroupNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("node_group", args), "invalid parameter: node_path must be a string");
}
TEST_F(SystemMiscSuite, NodeGroupUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["group_name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("node_group", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, NodeGroupMissingAction) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["group_name"] = JsonValue("y");
  expect_error_exact(call("node_group", args), "missing required parameter: action (one of: add, remove)");
}
TEST_F(SystemMiscSuite, NodeGroupUnknownAction) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["group_name"] = JsonValue("y");
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("node_group", args), "invalid parameter: action must be one of add|remove");
}
TEST_F(SystemMiscSuite, GameMonitorInvalidSession) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("report");
  expect_error_exact(call("game_monitor", args), "invalid parameter: session must be a recorded session id");
}
TEST_F(SystemMiscSuite, GameMonitorSessionWrongType) {
  JsonValue args = empty_args();
  args["session"] = JsonValue(1);
  expect_error_exact(call("game_monitor", args), "invalid parameter: session must be a string");
}
TEST_F(SystemMiscSuite, GameMonitorUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("game_monitor", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, RunGdscriptTestsRequiresConfirm) {
  expect_confirmation_required(call("run_gdscript_tests", empty_args()), "risk_ack_required");
}
TEST_F(SystemMiscSuite, RunGdscriptTestsMissingTestsWithConfirm) {
  expect_error_exact(call("run_gdscript_tests", with_confirm(empty_args())), "missing required parameter: tests (array of {\"name\": string, \"source\": string})");
}
TEST_F(SystemMiscSuite, RunGdscriptTestsInvalidItemWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  JsonValue tests(JsonValue::array_tag);
  tests.PushBack(JsonValue(1));
  args["tests"] = tests;
  JsonValue result = call("run_gdscript_tests", args);
  const JsonValue *cases = result.Find("cases");
  ASSERT_NE(cases, nullptr) << result.Dump();
  ASSERT_TRUE(cases->IsArray()) << result.Dump();
  ASSERT_FALSE(cases->GetArray().empty()) << result.Dump();
  const JsonValue *error = cases->GetArray().front().Find("error");
  ASSERT_NE(error, nullptr) << result.Dump();
  ASSERT_TRUE(error->IsString()) << result.Dump();
  EXPECT_EQ(error->GetString(), "invalid test item at index 0: expected an object with string fields 'name' and 'source'");
}
TEST_F(SystemMiscSuite, RunGdscriptTestsUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("run_gdscript_tests", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, CreateTilemapNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("create_tilemap", args), "invalid parameter: name must be a string");
}
TEST_F(SystemMiscSuite, CreateTilemapUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_tilemap", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, SetTilemapCellsMissingNodePath) {
  expect_error_exact(call("set_tilemap_cells", empty_args()), "missing required parameter: node_path");
}
TEST_F(SystemMiscSuite, SetTilemapCellsNodePathWrongType) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue(1);
  expect_error_exact(call("set_tilemap_cells", args), "invalid parameter: node_path must be a string");
}
TEST_F(SystemMiscSuite, SetTilemapCellsUnknownParam) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_tilemap_cells", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, CreateTilemapTilesetTileSizeWrongType) {
  JsonValue args = empty_args();
  args["tile_size"] = JsonValue("x");
  expect_error_exact(call("create_tilemap_tileset", args), "invalid parameter: tile_size must be an integer");
}
TEST_F(SystemMiscSuite, CreateTilemapTilesetUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_tilemap_tileset", args), "unknown parameter: bogus_param");
}
TEST_F(SystemMiscSuite, UpdateTilesetMissingName) {
  expect_error_exact(call("update_tileset", empty_args()), "missing required parameter: name");
}
TEST_F(SystemMiscSuite, UpdateTilesetNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("update_tileset", args), "invalid parameter: name must be a string");
}
TEST_F(SystemMiscSuite, UpdateTilesetUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("update_tileset", args), "unknown parameter: bogus_param");
}
}
