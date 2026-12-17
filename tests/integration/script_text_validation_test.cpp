#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using game_develop_autopilot::util::JsonValue;

class ScriptTextSuite : public IntegrationHarnessWithAllow {
 public:
  ScriptTextSuite() : IntegrationHarnessWithAllow("write") {}
};

class ExecuteScriptSuite : public IntegrationHarnessWithAllow {
 public:
  ExecuteScriptSuite() : IntegrationHarnessWithAllow("code_execute") {}
};

TEST_F(ExecuteScriptSuite, ExecuteScriptRequiresConfirm) {
  JsonValue result = call("execute_script", empty_args());
  expect_confirmation_required(result, "risk_ack_required");
}

TEST_F(ExecuteScriptSuite, ExecuteScriptWithConfirmMissingExpression) {
  JsonValue result = call("execute_script", with_confirm(empty_args()));
  expect_error_exact(result, "missing required parameter: expression or source_code");
}

TEST_F(ExecuteScriptSuite, ExecuteScriptBothForms) {
  JsonValue args = empty_args();
  args["expression"] = JsonValue("1 + 1");
  args["source_code"] = JsonValue("pass");
  JsonValue result = call("execute_script", with_confirm(args));
  expect_error_exact(result,
                     "invalid parameter: pass only one of expression/source_code");
}

TEST_F(ExecuteScriptSuite, ExecuteScriptEmptyExpression) {
  JsonValue args = empty_args();
  args["expression"] = JsonValue("");
  JsonValue result = call("execute_script", with_confirm(args));
  expect_error_exact(
      result, "invalid parameter: expression or source_code must not be empty");
}

TEST_F(ScriptTextSuite, CreateScriptMissingPath) {
  JsonValue result = call("create_script", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScriptTextSuite, CreateScriptMissingSourceCode) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://scripts/player.gd");
  JsonValue result = call("create_script", args);
  expect_error_exact(result, "missing required parameter: source_code");
}

TEST_F(ScriptTextSuite, PatchScriptMissingPath) {
  JsonValue result = call("patch_script", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScriptTextSuite, PatchScriptMissingAnchor) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://scripts/player.gd");
  JsonValue result = call("patch_script", args);
  expect_error_exact(result, "missing required parameter: anchor");
}

TEST_F(ScriptTextSuite, PatchScriptMissingReplacement) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("res://scripts/player.gd");
  args["anchor"] = JsonValue("pass");
  JsonValue result = call("patch_script", args);
  expect_error_exact(result, "missing required parameter: replacement");
}

TEST_F(ScriptTextSuite, AttachScriptToNodeMissingNodePath) {
  JsonValue result = call("attach_script_to_node", empty_args());
  expect_error_exact(result, "missing required parameter: node_path");
}

TEST_F(ScriptTextSuite, AttachScriptToNodeMissingScriptPath) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("Player");
  JsonValue result = call("attach_script_to_node", args);
  expect_error_exact(result, "missing required parameter: script_path");
}

TEST_F(ScriptTextSuite, DetachScriptFromNodeMissingNodePath) {
  JsonValue result = call("detach_script_from_node", empty_args());
  expect_error_exact(result, "missing required parameter: node_path");
}

TEST_F(ScriptTextSuite, GetScriptPropertyMissingProperty) {
  JsonValue result = call("get_script_property", empty_args());
  expect_error_exact(result, "missing required parameter: property");
}

TEST_F(ScriptTextSuite, GetScriptPropertyMissingTarget) {
  JsonValue args = empty_args();
  args["property"] = JsonValue("health");
  JsonValue result = call("get_script_property", args);
  expect_error_exact(result, "must provide either script_path or node_path");
}

TEST_F(ScriptTextSuite, SetScriptPropertyMissingNodePath) {
  JsonValue result = call("set_script_property", empty_args());
  expect_error_exact(result, "missing required parameter: node_path");
}

TEST_F(ScriptTextSuite, SetScriptPropertyMissingProperty) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("Player");
  JsonValue result = call("set_script_property", args);
  expect_error_exact(result, "missing required parameter: property");
}

TEST_F(ScriptTextSuite, SetScriptPropertyMissingValue) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("Player");
  args["property"] = JsonValue("health");
  JsonValue result = call("set_script_property", args);
  expect_error_exact(result, "missing required parameter: value");
}

TEST_F(ScriptTextSuite, CallScriptNodeMissingNodePath) {
  JsonValue result = call("call_script_node", empty_args());
  expect_error_exact(result, "missing required parameter: node_path");
}

TEST_F(ScriptTextSuite, CallScriptNodeMissingFunction) {
  JsonValue args = empty_args();
  args["node_path"] = JsonValue("Player");
  JsonValue result = call("call_script_node", args);
  expect_error_exact(result, "missing required parameter: function");
}

TEST_F(ScriptTextSuite, ReloadScriptMissingPath) {
  JsonValue result = call("reload_script", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScriptTextSuite, GetScriptPropertyListMissingPath) {
  JsonValue result = call("get_script_property_list", empty_args());
  expect_error_exact(result, "missing required parameter: path");
}

TEST_F(ScriptTextSuite, FontMissingAction) {
  JsonValue result = call("font", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(ScriptTextSuite, FontUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("font", args);
  expect_error_exact(
      result,
      "invalid parameter: action must be one of "
      "create|set_data|set_antialiasing|set_hinting|system_path");
}

TEST_F(ScriptTextSuite, FontSystemPathMissingFontName) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("system_path");
  JsonValue result = call("font", args);
  expect_error_exact(result, "missing required parameter: font_name");
}

TEST_F(ScriptTextSuite, ShapedTextMissingAction) {
  JsonValue result = call("shaped_text", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(ScriptTextSuite, ShapedTextUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("shaped_text", args);
  expect_error_exact(
      result, "invalid parameter: action must be one of create|add_string|get_size");
}

TEST_F(ScriptTextSuite, TextQueryMissingAction) {
  JsonValue result = call("text_query", empty_args());
  expect_error_exact(result, "missing required parameter: action");
}

TEST_F(ScriptTextSuite, TextQueryUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus");
  JsonValue result = call("text_query", args);
  expect_error_exact(
      result, "invalid parameter: action must be one of has_feature|locale_right_to_left");
}

} // namespace

