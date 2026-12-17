#include "core/control/invocation_service.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "util/tool_outcome.hpp"
#include "support/gcp_dispatcher_fixture.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {

using namespace gda;
using namespace gda::control;
using namespace gda::control::fixture;

InvocationRequest make_request(const std::string &program) {
  InvocationRequest request;
  request.request_id = "req-map-1";
  request.instance_id = "inst-map-1";
  request.program = program;
  return request;
}

TEST(NativeErrorMappingTest, ExportProbeMapsToExportInProgress) {
  StaticExportProbe probe;
  probe.set(true);
  RecordingSink sink;
  InvocationService service(
      InvocationDeps{nullptr, &probe, &sink, nullptr, true});

  const InvocationResult result = service.invoke(make_request("{}"));
  EXPECT_EQ(result.status, gcp::Status::error);
  EXPECT_EQ(result.error, gcp::ErrorCode::export_in_progress);
  EXPECT_NE(result.error_message.find("export in progress"), std::string::npos);
  EXPECT_EQ(sink.call_count(), 0u);
  EXPECT_EQ(service.consume_new_errors("req-map-1"), 1);
}

TEST(NativeErrorMappingTest, MissingSinkMapsToResultUnknown) {
  InvocationService service;
  const InvocationResult result = service.invoke(make_request("{}"));
  EXPECT_EQ(result.status, gcp::Status::error);
  EXPECT_EQ(result.error, gcp::ErrorCode::result_unknown);
  EXPECT_NE(result.error_message.find("no dispatch sink"), std::string::npos);
}

TEST(NativeErrorMappingTest, ConfirmationErrorPreservesCodeAndMessage) {
  InvocationResult denied;
  denied.status = gcp::Status::error;
  denied.error = gcp::ErrorCode::confirmation_required;
  denied.error_message = "confirmation required";
  FixedSink sink(denied);
  InvocationService service({nullptr, nullptr, &sink});
  const InvocationResult result = service.invoke(make_request("{}"));
  EXPECT_EQ(result.status, denied.status);
  EXPECT_EQ(result.error, denied.error);
  EXPECT_EQ(result.error_message, denied.error_message);
  EXPECT_EQ(service.consume_new_errors("req-map-1"), 1);
}

TEST(NativeErrorMappingTest, ErrorCodesKeepStableNumericAndSymbolContract) {
  EXPECT_EQ(gcp::error_numeric(gcp::ErrorCode::export_in_progress), 11);
  EXPECT_EQ(gcp::error_numeric(gcp::ErrorCode::main_thread_timeout), 12);
  EXPECT_EQ(gcp::error_numeric(gcp::ErrorCode::confirmation_required), 13);
  EXPECT_STREQ(gcp::to_string(gcp::ErrorCode::export_in_progress),
               "export_in_progress");
  EXPECT_EQ(gcp::error_from_numeric(11), gcp::ErrorCode::export_in_progress);
  EXPECT_EQ(gcp::error_from_numeric(13),
            gcp::ErrorCode::confirmation_required);
}

TEST(NativeErrorMappingTest, CanonicalTableDrivesGcpWireMapping) {
  for (const gcp::ErrorEntry &entry : gcp::error_table()) {
    const game_develop_autopilot::util::ErrorCode canonical =
        game_develop_autopilot::util::error_code_from_string(entry.symbol);
    EXPECT_EQ(entry.numeric, game_develop_autopilot::util::to_gcp(canonical));
    EXPECT_STREQ(gcp::to_string(entry.code),
                 game_develop_autopilot::util::to_string(canonical));
  }
  EXPECT_EQ(game_develop_autopilot::util::error_code_from_string("unknown_handler_code"),
            game_develop_autopilot::util::ErrorCode::internal_error);
  EXPECT_EQ(game_develop_autopilot::util::to_cli_exit(
                game_develop_autopilot::util::ErrorCode::confirmation_required),
            4);
}

} // namespace
