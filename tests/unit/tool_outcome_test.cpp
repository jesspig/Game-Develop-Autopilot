#include "util/tool_outcome.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {

using game_develop_autopilot::util::ErrorCode;
using game_develop_autopilot::util::JsonValue;
using game_develop_autopilot::util::ToolOutcome;

TEST(ToolOutcomeTest, ErrorCodeTableRoundTripsSymbolsAndNumbers) {
  for (const game_develop_autopilot::util::ErrorCodeEntry &entry :
       game_develop_autopilot::util::kErrorCodeTable) {
    EXPECT_STREQ(game_develop_autopilot::util::to_string(entry.code), entry.symbol);
    EXPECT_EQ(game_develop_autopilot::util::error_code_from_string(entry.symbol), entry.code);
    EXPECT_EQ(game_develop_autopilot::util::error_code_numeric(entry.code), entry.numeric);
    EXPECT_EQ(game_develop_autopilot::util::error_code_from_numeric(entry.numeric), entry.code);
    EXPECT_EQ(game_develop_autopilot::util::to_gcp(entry.code), entry.numeric);
    EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(entry.code), entry.cli_exit_code);
  }
}

TEST(ToolOutcomeTest, GcpWireNumbersStayStable) {
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::none), 0);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::unsupported_version), 6);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::auth_failed), 7);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::instance_mismatch), 8);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::result_unknown), 9);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::cursor_expired), 10);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::export_in_progress), 11);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::main_thread_timeout), 12);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::confirmation_required), 13);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::task_not_found), 14);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::backpressure_exceeded), 15);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::digest_mismatch), 16);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::missing_parameter), 17);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::invalid_type), 18);
  EXPECT_EQ(game_develop_autopilot::util::to_gcp(ErrorCode::unknown_parameter), 19);
}

TEST(ToolOutcomeTest, UnknownCodesDegradeToInternalError) {
  EXPECT_EQ(game_develop_autopilot::util::error_code_from_string("some_handler_code"),
            ErrorCode::internal_error);
  EXPECT_EQ(game_develop_autopilot::util::error_code_from_string(""), ErrorCode::none);
  EXPECT_EQ(game_develop_autopilot::util::error_code_from_numeric(999),
            ErrorCode::internal_error);
}

TEST(ToolOutcomeTest, CliExitMappingMatchesCliTable) {
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::none), 0);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::internal_error), 1);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::unsupported_version), 2);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::result_unknown), 1);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::export_in_progress), 2);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::main_thread_timeout), 2);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::confirmation_required), 4);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::task_not_found), 1);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(ErrorCode::digest_mismatch), 1);
}

TEST(ToolOutcomeTest, JsonErrorAdaptsOnceAndKeepsWireShape) {
  JsonValue result(JsonValue::object_tag);
  result["error"] = JsonValue("export is running");
  result["code"] = JsonValue("export_in_progress");
  result["retryable"] = JsonValue(true);
  result["tool"] = JsonValue("scene");
  const std::string original = result.Dump();

  const ToolOutcome outcome = ToolOutcome::from_json(result);
  EXPECT_FALSE(outcome.ok);
  EXPECT_EQ(outcome.code, ErrorCode::export_in_progress);
  EXPECT_EQ(outcome.message, "export is running");
  EXPECT_TRUE(outcome.retryable);
  EXPECT_EQ(outcome.to_json().Dump(), original);
}

TEST(ToolOutcomeTest, StructuredErrorProvidesCodeAndDetails) {
  JsonValue result(JsonValue::object_tag);
  JsonValue structured(JsonValue::object_tag);
  structured["code"] = JsonValue("engine_error");
  structured["operation"] = JsonValue("save");
  result["structured_error"] = structured;
  result["error"] = JsonValue("save failed");

  const ToolOutcome outcome = ToolOutcome::from_json(result);
  EXPECT_FALSE(outcome.ok);
  EXPECT_EQ(outcome.code, ErrorCode::internal_error);
  EXPECT_EQ(outcome.message, "save failed");
  EXPECT_TRUE(outcome.details.IsObject());
  EXPECT_EQ(outcome.details.Find("operation")->GetString(), "save");
}

TEST(ToolOutcomeTest, SuccessPayloadIsPreserved) {
  JsonValue payload(JsonValue::object_tag);
  payload["result"] = JsonValue("done");
  const ToolOutcome outcome = ToolOutcome::from_json(payload);
  EXPECT_TRUE(outcome.ok);
  EXPECT_EQ(outcome.code, ErrorCode::none);
  EXPECT_EQ(outcome.to_json().Dump(), payload.Dump());
}

TEST(ToolOutcomeTest, IsErrorIsSingleVerdict) {
  JsonValue ok(JsonValue::object_tag);
  ok["ok"] = JsonValue(true);
  EXPECT_FALSE(game_develop_autopilot::util::is_error(ok));
  JsonValue failed(JsonValue::object_tag);
  failed["ok"] = JsonValue(false);
  EXPECT_TRUE(game_develop_autopilot::util::is_error(failed));
  JsonValue runtime(JsonValue::object_tag);
  runtime["runtime_error"] = JsonValue(true);
  EXPECT_TRUE(game_develop_autopilot::util::is_error(runtime));
  EXPECT_FALSE(game_develop_autopilot::util::is_error(JsonValue(JsonValue::array_tag)));
}

} // namespace

TEST(ToolOutcomeTest, StructuredObjectErrorExtractsMessageAndCode) {
  JsonValue result(JsonValue::object_tag);
  JsonValue error(JsonValue::object_tag);
  error["code"] = JsonValue("tool_failure");
  error["message"] = JsonValue("boom");
  error["retryable"] = JsonValue(true);
  result["error"] = error;
  const ToolOutcome outcome = ToolOutcome::from_json(result);
  EXPECT_FALSE(outcome.ok);
  EXPECT_EQ(outcome.message, "boom");
  EXPECT_EQ(outcome.code, ErrorCode::internal_error);
  EXPECT_TRUE(outcome.retryable);
  ASSERT_TRUE(outcome.details.IsObject());
  EXPECT_EQ(outcome.details.Find("unknown_code")->GetString(), "tool_failure");
  EXPECT_EQ(outcome.to_json().Dump(), result.Dump());
}

TEST(ToolOutcomeTest, UnknownSymbolIsPreservedInDetails) {
  JsonValue result(JsonValue::object_tag);
  result["error"] = JsonValue("handler failed");
  result["code"] = JsonValue("some_handler_code");
  const ToolOutcome outcome = ToolOutcome::from_json(result);
  EXPECT_EQ(outcome.code, ErrorCode::internal_error);
  ASSERT_TRUE(outcome.details.IsObject());
  EXPECT_EQ(outcome.details.Find("unknown_code")->GetString(), "some_handler_code");
}

TEST(ToolOutcomeTest, FailureDetailsSurviveSerialization) {
  const ToolOutcome outcome = ToolOutcome::failure(
      ErrorCode::invalid_type, "bad argument", false, JsonValue(std::string("detail text")));
  const JsonValue json = outcome.to_json();
  const ToolOutcome restored = ToolOutcome::from_json(json);
  EXPECT_EQ(restored.details.GetString(), "detail text");
}

TEST(ToolOutcomeTest, DefaultEmptyPayloadFailureStillSerializesError) {
  ToolOutcome outcome;
  outcome.ok = false;
  outcome.code = ErrorCode::invalid_type;
  outcome.message = "direct failure";
  outcome.retryable = true;
  const JsonValue json = outcome.to_json();
  const ToolOutcome restored = ToolOutcome::from_json(json);
  EXPECT_FALSE(restored.ok);
  EXPECT_EQ(restored.code, ErrorCode::invalid_type);
  EXPECT_EQ(restored.message, "direct failure");
  EXPECT_TRUE(restored.retryable);
}