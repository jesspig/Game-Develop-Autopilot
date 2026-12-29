#include "core/server_error_response.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "support/source_tree.hpp"

#include <gtest/gtest.h>

#include <string>

using game_develop_autopilot::server_error_response::build;
using game_develop_autopilot::util::JsonValue;

namespace {

constexpr const char *kTraceparent =
    "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01";

} // namespace

TEST(ServerErrorResponseTest, EchoesRequestIdForBackpressure) {
  const JsonValue doc = JsonValue::Parse(
      R"({"v":1,"kind":"request","id":"req-42","method":"program.run","params":[],"deadline_ms":30000})");
  const auto envelope = build(doc, "inst-1", gda::gcp::ErrorCode::backpressure_exceeded,
                              "too many in-flight IPC requests", kTraceparent, "unknown");
  EXPECT_EQ(envelope.id, "r-req-42");
  ASSERT_TRUE(envelope.request_id.has_value());
  EXPECT_EQ(*envelope.request_id, "req-42");
  EXPECT_EQ(envelope.method, "program.run");
  EXPECT_EQ(envelope.status, gda::gcp::Status::error);
  EXPECT_EQ(envelope.error, gda::gcp::ErrorCode::backpressure_exceeded);
  EXPECT_EQ(envelope.trace.traceparent, kTraceparent);
  EXPECT_TRUE(gda::gcp::validate_envelope(envelope).empty());
}

TEST(ServerErrorResponseTest, KeepsProtocolErrorIdentityForUnparseableFrames) {
  const JsonValue doc = JsonValue::Parse(R"({})");
  const auto envelope = build(doc, "inst-1", gda::gcp::ErrorCode::result_unknown,
                              "message parse failed", kTraceparent,
                              "gcp-protocol-error");
  EXPECT_EQ(envelope.id, "gcp-protocol-error");
  ASSERT_TRUE(envelope.request_id.has_value());
  EXPECT_EQ(*envelope.request_id, "gcp-protocol-error");
  EXPECT_EQ(envelope.method, "hello");
  EXPECT_EQ(envelope.status, gda::gcp::Status::error);
  EXPECT_EQ(envelope.error, gda::gcp::ErrorCode::result_unknown);
  EXPECT_TRUE(gda::gcp::validate_envelope(envelope).empty());
}

TEST(ServerErrorResponseTest, ServerContextGuardsReentryAndDirectoryErrors) {
  const std::string source =
      gda_test::read_source("src/core/server_context.cpp");
  EXPECT_NE(source.find("if (running_)"), std::string::npos);
  EXPECT_NE(source.find("server_error_response::build"), std::string::npos);
  EXPECT_EQ(source.find(R"(envelope.id = "gcp-backpressure";)"), std::string::npos);
  EXPECT_EQ(source.find(R"(envelope.id = "gcp-protocol-error";)"), std::string::npos);
}
