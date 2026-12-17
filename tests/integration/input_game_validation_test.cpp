#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;
using JsonValue = game_develop_autopilot::util::JsonValue;

class InputGameSuite : public IntegrationHarnessWithAllow {
 public:
  InputGameSuite() : IntegrationHarnessWithAllow("game_runtime") {}
};

TEST_F(InputGameSuite, GetInputStateMissingName) {
  expect_error_exact(call("get_input_state", empty_args()), "missing required parameter: name");
}
TEST_F(InputGameSuite, GetInputStateNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("get_input_state", args), "invalid parameter: name must be a string");
}
TEST_F(InputGameSuite, GetInputStateUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_input_state", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, GetInputStateMissingAction) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("ui_accept");
  expect_error_exact(call("get_input_state", args), "missing required parameter: action");
}
TEST_F(InputGameSuite, InputActionMissingName) {
  expect_error_exact(call("input_action", empty_args()), "missing required parameter: name");
}
TEST_F(InputGameSuite, InputActionNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("input_action", args), "invalid parameter: name must be a string");
}
TEST_F(InputGameSuite, InputActionUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("input_action", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, InputActionMissingAction) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("ui_accept");
  expect_error_exact(call("input_action", args), "missing required parameter: action");
}
TEST_F(InputGameSuite, InputKeyMissingKey) {
  expect_error_exact(call("input_key", empty_args()), "missing required parameter: key");
}
TEST_F(InputGameSuite, InputKeyKeyWrongType) {
  JsonValue args = empty_args();
  args["key"] = JsonValue(1);
  expect_error_exact(call("input_key", args), "invalid parameter: key must be a string");
}
TEST_F(InputGameSuite, InputKeyUnknownParam) {
  JsonValue args = empty_args();
  args["key"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("input_key", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, InputKeyMissingAction) {
  JsonValue args = empty_args();
  args["key"] = JsonValue("SPACE");
  expect_error_exact(call("input_key", args), "missing required parameter: action");
}
TEST_F(InputGameSuite, InputMouseMissingAction) {
  expect_error_exact(call("input_mouse", empty_args()), "missing required parameter: action");
}
TEST_F(InputGameSuite, InputMouseActionWrongType) {
  JsonValue args = empty_args();
  args["action"] = JsonValue(1);
  expect_error_exact(call("input_mouse", args), "invalid parameter: action must be a string");
}
TEST_F(InputGameSuite, InputMouseUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("input_mouse", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, InputTextMissingText) {
  expect_error_exact(call("input_text", empty_args()), "missing required parameter: text");
}
TEST_F(InputGameSuite, InputTextTextWrongType) {
  JsonValue args = empty_args();
  args["text"] = JsonValue(1);
  expect_error_exact(call("input_text", args), "invalid parameter: text must be a string");
}
TEST_F(InputGameSuite, InputTextUnknownParam) {
  JsonValue args = empty_args();
  args["text"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("input_text", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, InputTextMissingAction) {
  JsonValue args = empty_args();
  args["text"] = JsonValue("x");
  expect_error_exact(call("input_text", args), "missing required parameter: action");
}
TEST_F(InputGameSuite, InputGamepadMissingAction) {
  expect_error_exact(call("input_gamepad", empty_args()), "missing required parameter: action");
}
TEST_F(InputGameSuite, InputGamepadUnknownAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("input_gamepad", args), "invalid parameter: action must be one of start_vibration|stop_vibration");
}
TEST_F(InputGameSuite, InputGamepadUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("input_gamepad", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, GetInputMapMissingAction) {
  expect_error_exact(call("get_input_map", empty_args()), "missing required parameter: action");
}
TEST_F(InputGameSuite, GetInputMapUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_input_map", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, SetInputMapActionMissingName) {
  expect_error_exact(call("set_input_map_action", empty_args()), "missing required parameter: name");
}
TEST_F(InputGameSuite, SetInputMapActionNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("set_input_map_action", args), "invalid parameter: name must be a string");
}
TEST_F(InputGameSuite, SetInputMapActionUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_input_map_action", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, SetInputMapActionMissingAction) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  expect_error_exact(call("set_input_map_action", args), "missing required parameter: action");
}
TEST_F(InputGameSuite, EraseInputMapMissingName) {
  expect_error_exact(call("erase_input_map", empty_args()), "missing required parameter: name");
}
TEST_F(InputGameSuite, EraseInputMapNameWrongType) {
  JsonValue args = empty_args();
  args["name"] = JsonValue(1);
  expect_error_exact(call("erase_input_map", args), "invalid parameter: name must be a string");
}
TEST_F(InputGameSuite, EraseInputMapUnknownParam) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("erase_input_map", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, EraseInputMapMissingAction) {
  JsonValue args = empty_args();
  args["name"] = JsonValue("x");
  expect_error_exact(call("erase_input_map", args), "missing required parameter: action");
}
TEST_F(InputGameSuite, SaveInputMapActionsWrongType) {
  JsonValue args = empty_args();
  args["actions"] = JsonValue("x");
  expect_error_exact(call("save_input_map", args), "invalid parameter: actions must be an array");
}
TEST_F(InputGameSuite, SaveInputMapUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("save_input_map", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, GetGameStateMissingAction) {
  expect_error_exact(call("get_game_state", empty_args()), "missing required parameter: action (status|session|input|job)");
}
TEST_F(InputGameSuite, GetGameStateInvalidAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("get_game_state", args), "invalid parameter: action must be one of status|session|input|job");
}
TEST_F(InputGameSuite, GetGameUiMissingAction) {
  expect_error_exact(call("get_game_ui", empty_args()), "missing required parameter: action (elements)");
}
TEST_F(InputGameSuite, GetGameUiInvalidAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("get_game_ui", args), "invalid parameter: action must be one of elements");
}
TEST_F(InputGameSuite, GetGameEvidenceMissingAction) {
  expect_error_exact(call("get_game_evidence", empty_args()), "missing required parameter: action (sample|collect|validate)");
}
TEST_F(InputGameSuite, GetGameEvidenceInvalidAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("get_game_evidence", args), "invalid parameter: action must be one of sample|collect|validate");
}
TEST_F(InputGameSuite, GameScriptRequiresConfirm) {
  expect_confirmation_required(call("game_script", empty_args()), "risk_ack_required");
}
TEST_F(InputGameSuite, GameScriptMissingActionWithConfirm) {
  expect_error_exact(call("game_script", with_confirm(empty_args())), "missing required parameter: action (execute|start_job)");
}
TEST_F(InputGameSuite, GameScriptInvalidActionWithConfirm) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("game_script", with_confirm(args)), "invalid parameter: action must be one of execute|start_job");
}
TEST_F(InputGameSuite, GameInputRequiresConfirm) {
  expect_confirmation_required(call("game_input", empty_args()), "risk_ack_required");
}
TEST_F(InputGameSuite, GameInputMissingActionWithConfirm) {
  expect_error_exact(call("game_input", with_confirm(empty_args())), "missing required parameter: action (queue|wait|sequence)");
}
TEST_F(InputGameSuite, GameInputInvalidActionWithConfirm) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("game_input", with_confirm(args)), "invalid parameter: action must be one of queue|wait|sequence");
}
TEST_F(InputGameSuite, GetGameLocalizationMissingAction) {
  expect_error_exact(call("get_game_localization", empty_args()), "missing required parameter: action (locale|list|translate)");
}
TEST_F(InputGameSuite, GetGameLocalizationInvalidAction) {
  JsonValue args = empty_args();
  args["action"] = JsonValue("bogus_action");
  expect_error_exact(call("get_game_localization", args), "invalid parameter: action must be one of locale|list|translate");
}
TEST_F(InputGameSuite, ClickGameUiElementRequiresConfirm) {
  expect_confirmation_required(call("click_game_ui_element", empty_args()), "risk_ack_required");
}
TEST_F(InputGameSuite, ClickGameUiElementMissingPathOrTextWithConfirm) {
  expect_error_exact(call("click_game_ui_element", with_confirm(empty_args())), "missing required parameter: path or text (non-empty node path from get_game_ui_elements, or visible element text; path takes priority when both are given)");
}
TEST_F(InputGameSuite, ClickGameUiElementUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("click_game_ui_element", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, ReloadGameScriptsRequiresConfirm) {
  expect_confirmation_required(call("reload_game_scripts", empty_args()), "risk_ack_required");
}
TEST_F(InputGameSuite, ReloadGameScriptsMissingPathsWithConfirm) {
  expect_error_exact(call("reload_game_scripts", with_confirm(empty_args())), "missing required parameter: paths");
}
TEST_F(InputGameSuite, ReloadGameScriptsPathsWrongTypeWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["paths"] = JsonValue("x");
  expect_error_exact(call("reload_game_scripts", args), "invalid parameter: paths must be an array");
}
TEST_F(InputGameSuite, ReloadGameScriptsUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["paths"] = JsonValue(JsonValue::array_tag);
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("reload_game_scripts", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, ReloadGameScriptsEmptyPathsWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["paths"] = JsonValue(JsonValue::array_tag);
  expect_error_exact(call("reload_game_scripts", args), "reload_game_scripts requires paths: non-empty array of res:// script paths");
}
TEST_F(InputGameSuite, SetGameLocaleRequiresConfirm) {
  expect_confirmation_required(call("set_game_locale", empty_args()), "risk_ack_required");
}
TEST_F(InputGameSuite, SetGameLocaleMissingLocaleWithConfirm) {
  expect_error_exact(call("set_game_locale", with_confirm(empty_args())), "missing required parameter: locale");
}
TEST_F(InputGameSuite, SetGameLocaleLocaleWrongTypeWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["locale"] = JsonValue(1);
  expect_error_exact(call("set_game_locale", args), "invalid parameter: locale must be a string");
}
TEST_F(InputGameSuite, SetGameLocaleUnknownParamWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["locale"] = JsonValue("x");
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("set_game_locale", args), "unknown parameter: bogus_param");
}
TEST_F(InputGameSuite, SetGameLocaleEmptyWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["locale"] = JsonValue("");
  expect_error_exact(call("set_game_locale", args), "missing required parameter: locale (non-empty locale in en or en_US format, e.g. en_US)");
}
TEST_F(InputGameSuite, SetGameLocaleInvalidWithConfirm) {
  JsonValue args = empty_args();
  args = with_confirm(args);
  args["locale"] = JsonValue("bogus locale!");
  expect_error_exact(call("set_game_locale", args), "invalid locale 'bogus locale!': expected en or en_US format (e.g. en_US, zh_CN)");
}
TEST_F(InputGameSuite, GetGameLogEntriesLimitWrongType) {
  JsonValue args = empty_args();
  args["limit"] = JsonValue("x");
  expect_error_exact(call("get_game_log_entries", args), "invalid parameter: limit must be an integer");
}
TEST_F(InputGameSuite, GetGameLogEntriesFilterWrongType) {
  JsonValue args = empty_args();
  args["filter"] = JsonValue(1);
  expect_error_exact(call("get_game_log_entries", args), "invalid parameter: filter must be a string");
}
TEST_F(InputGameSuite, GetGameLogEntriesUnknownParam) {
  JsonValue args = empty_args();
  args["bogus_param"] = JsonValue(1);
  expect_error_exact(call("get_game_log_entries", args), "unknown parameter: bogus_param");
}
}
