#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "model/envelope.hpp"
#include "model/exit_codes.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"

using gda::cli::model::EnvelopeMeta;
using gda::cli::model::ExitCode;
using gda::cli::model::JsonValue;

TEST(ExitCodesContract, SixSemanticsHaveStableValuesAndNames) {
  using namespace gda::cli::model;
  EXPECT_EQ(exit_value(ExitCode::kSuccess), 0);
  EXPECT_EQ(exit_value(ExitCode::kToolFailure), 1);
  EXPECT_EQ(exit_value(ExitCode::kTransport), 2);
  EXPECT_EQ(exit_value(ExitCode::kUsage), 3);
  EXPECT_EQ(exit_value(ExitCode::kConfirmationRequired), 4);
  EXPECT_EQ(exit_value(ExitCode::kInterrupted), 130);
  EXPECT_EQ(error_code_name(ExitCode::kSuccess), "OK");
  EXPECT_EQ(error_code_name(ExitCode::kToolFailure), "TOOL_FAILURE");
  EXPECT_EQ(error_code_name(ExitCode::kTransport), "TRANSPORT_FAILURE");
  EXPECT_EQ(error_code_name(ExitCode::kUsage), "USAGE_ERROR");
  EXPECT_EQ(error_code_name(ExitCode::kConfirmationRequired), "CONFIRMATION_REQUIRED");
  EXPECT_EQ(error_code_name(ExitCode::kInterrupted), "INTERRUPTED");
  for (ExitCode code : {ExitCode::kSuccess, ExitCode::kToolFailure, ExitCode::kTransport, ExitCode::kUsage,
                        ExitCode::kConfirmationRequired, ExitCode::kInterrupted}) {
    EXPECT_EQ(exit_code_from_value(exit_value(code)), code);
    EXPECT_FALSE(exit_code_meaning(code).empty());
  }
  EXPECT_EQ(gda::cli::platform::interrupt_exit_code(), 130);
}

TEST(ExitCodesContract, GcpErrorMappingIsFrozen) {
  using namespace gda::cli::model;
  const std::vector<std::pair<int, int>> expected = {
      {0, 0},   {1, 1},   {6, 2},   {7, 2},   {8, 2},   {9, 1},   {10, 2},
      {11, 2},  {12, 2},  {13, 4},  {14, 1},  {15, 2},  {16, 1},  {17, 1},
      {18, 1},  {19, 1},  {20, 2},  {21, 3}, {22, 3}, {23, 3}, {24, 2},
      {-32000, 1}, {-32602, 1}, {-32601, 1}};
  EXPECT_EQ(gcp_exit_mappings(), expected);
  for (const auto& mapping : expected) {
    EXPECT_EQ(exit_value(exit_code_for_gcp_error(mapping.first)), mapping.second);
  }
  EXPECT_EQ(exit_code_for_gcp_error(424242), ExitCode::kToolFailure);
}

TEST(ExitCodesContract, FailureEnvelopeCarriesSemanticCode) {
  using namespace gda::cli::model;
  const std::vector<std::pair<ExitCode, std::string>> cases = {
      {ExitCode::kToolFailure, "TOOL_FAILURE"},
      {ExitCode::kTransport, "TRANSPORT_FAILURE"},
      {ExitCode::kUsage, "USAGE_ERROR"},
      {ExitCode::kConfirmationRequired, "CONFIRMATION_REQUIRED"},
      {ExitCode::kInterrupted, "INTERRUPTED"}};
  for (const auto& item : cases) {
    const JsonValue envelope =
        failure_envelope("get", item.first, "message", false, "", nullptr, EnvelopeMeta());
    const JsonValue* error = envelope.find("error");
    ASSERT_NE(error, nullptr);
    EXPECT_EQ(error->find("code")->as_string(), item.second);
    EXPECT_EQ(error->find("request_sent")->as_boolean(), false);
    EXPECT_EQ(envelope.find("ok")->as_boolean(), false);
  }
}
