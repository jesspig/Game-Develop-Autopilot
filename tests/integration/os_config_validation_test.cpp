#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class OsConfigSuite : public IntegrationHarnessWithAllow {
 public:
  OsConfigSuite() : IntegrationHarnessWithAllow("code_execute") {}
};

TEST_F(OsConfigSuite, OsProcessRequiresConfirm) {
  expect_confirmation_required(call("os_process", empty_args()), "risk_ack_required");
}
TEST_F(OsConfigSuite, OsProcessMissingActionWithConfirm) {
  expect_error_exact(call("os_process", with_confirm(empty_args())), "missing required parameter: action");
}
TEST_F(OsConfigSuite, OsProcessUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_process", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OsEnvironmentRequiresConfirm) {
  expect_confirmation_required(call("os_environment", empty_args()), "risk_ack_required");
}
TEST_F(OsConfigSuite, OsEnvironmentMissingActionWithConfirm) {
  expect_error_exact(call("os_environment", with_confirm(empty_args())), "missing required parameter: action");
}
TEST_F(OsConfigSuite, OsEnvironmentUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_environment", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OsTimeMissingAction) {
  expect_error_exact(call("os_time", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, OsTimeActionWrongType) {
  JsonValue args = empty_args();
  args["action"] = JsonValue(1);
  expect_error_exact(call("os_time", args), "invalid parameter: action must be a string");
}
TEST_F(OsConfigSuite, OsTimeUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_time", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OsSystemInfoMissingAction) {
  expect_error_exact(call("os_system_info", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, OsSystemInfoUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_system_info", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OsFileTextMissingAction) {
  expect_error_exact(call("os_file_text", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, OsFileTextUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_file_text", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OsFileWriteMissingAction) {
  expect_error_exact(call("os_file_write", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, OsFileWriteTrashRequiresConfirm) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("trash");
  JsonValue result = call("os_file_write", args);
  expect_error_exact(result, "trash removes a file from its original location; retry with confirm=true");
  expect_error_code(result, "confirmation_required");
}
TEST_F(OsConfigSuite, OsFileWriteUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_file_write", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OsFileManagerMissingPath) {
  expect_error_exact(call("os_file_manager", empty_args()), "missing required parameter: path");
}
TEST_F(OsConfigSuite, OsFileManagerPathWrongType) {
  JsonValue args = empty_args();
  args["path"] = JsonValue(1);
  expect_error_exact(call("os_file_manager", args), "invalid parameter: path must be a string");
}
TEST_F(OsConfigSuite, OsFileManagerUnknownParam) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("os_file_manager", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, CreateCsharpScriptMissingPath) {
  expect_error_exact(call("create_csharp_script", empty_args()), "missing required parameter: path");
}
TEST_F(OsConfigSuite, CreateCsharpScriptMissingSourceCode) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("x");
  expect_error_exact(call("create_csharp_script", args), "missing required parameter: source_code");
}
TEST_F(OsConfigSuite, CreateCsharpScriptPathWrongType) {
  JsonValue args = empty_args();
  args["path"] = JsonValue(1);
  expect_error_exact(call("create_csharp_script", args), "invalid parameter: path must be a string");
}
TEST_F(OsConfigSuite, CreateCsharpScriptUnknownParam) {
  JsonValue args = empty_args();
  args["path"] = JsonValue("x");
  args["source_code"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("create_csharp_script", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, OpenOsPathRequiresConfirm) {
  expect_confirmation_required(call("open_os_path", empty_args()), "risk_ack_required");
}
TEST_F(OsConfigSuite, OpenOsPathMissingUriWithConfirm) {
  expect_error_exact(call("open_os_path", with_confirm(empty_args())), "missing required parameter: uri");
}
TEST_F(OsConfigSuite, OpenOsPathUriWrongTypeWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["uri"] = JsonValue(1);
  expect_error_exact(call("open_os_path", args), "invalid parameter: uri must be a string");
}
TEST_F(OsConfigSuite, OpenOsPathUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["uri"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("open_os_path", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, ShowOsAlertMissingText) {
  expect_error_exact(call("show_os_alert", empty_args()), "missing required parameter: text");
}
TEST_F(OsConfigSuite, ShowOsAlertTextWrongType) {
  JsonValue args = empty_args();
  args["text"] = JsonValue(1);
  expect_error_exact(call("show_os_alert", args), "invalid parameter: text must be a string");
}
TEST_F(OsConfigSuite, ShowOsAlertUnknownParam) {
  JsonValue args = empty_args();
  args["text"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("show_os_alert", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, GetProjectSettingsMissingName) {
  expect_error_exact(call("get_project_settings", empty_args()), "missing required parameter: name");
}
TEST_F(OsConfigSuite, GetProjectSettingsNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("get_project_settings", args), "invalid parameter: name must be a string");
}
TEST_F(OsConfigSuite, GetProjectSettingsUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_project_settings", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, UpdateProjectSettingsMissingAction) {
  expect_error_exact(call("update_project_settings", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, UpdateProjectSettingsUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("update_project_settings", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, GetEditorSettingsMissingName) {
  expect_error_exact(call("get_editor_settings", empty_args()), "missing required parameter: name");
}
TEST_F(OsConfigSuite, GetEditorSettingsNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("get_editor_settings", args), "invalid parameter: name must be a string");
}
TEST_F(OsConfigSuite, GetEditorSettingsUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_editor_settings", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, UpdateEditorSettingsMissingName) {
  expect_error_exact(call("update_editor_settings", empty_args()), "missing required parameter: name");
}
TEST_F(OsConfigSuite, UpdateEditorSettingsMissingValue) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  expect_error_exact(call("update_editor_settings", args), "missing required parameter: value");
}
TEST_F(OsConfigSuite, UpdateEditorSettingsNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("update_editor_settings", args), "invalid parameter: name must be a string");
}
TEST_F(OsConfigSuite, UpdateEditorSettingsUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["value"] = JsonValue(1);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("update_editor_settings", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, GetEngineStateMissingAction) {
  expect_error_exact(call("get_engine_state", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, GetEngineStateUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_engine_state", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, UpdateEngineStateMissingAction) {
  expect_error_exact(call("update_engine_state", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, UpdateEngineStateScaleWrongType) {
  JsonValue args = empty_args();
  args["scale"] = JsonValue("x");
  expect_error_exact(call("update_engine_state", args), "invalid parameter: scale must be a number");
}
TEST_F(OsConfigSuite, UpdateEngineStateUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("update_engine_state", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, GetAutoloadsMissingAction) {
  expect_error_exact(call("get_autoloads", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, GetAutoloadsUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_autoloads", args), "unknown parameter: bogus_param");
}
TEST_F(OsConfigSuite, UpdateAutoloadsMissingAction) {
  expect_error_exact(call("update_autoloads", empty_args()), "missing required parameter: action");
}
TEST_F(OsConfigSuite, UpdateAutoloadsUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("update_autoloads", args), "unknown parameter: bogus_param");
}
}
