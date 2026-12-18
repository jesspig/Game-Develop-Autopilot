#include "core/control/invocation_service.hpp"
#include "support/gcp_dispatcher_fixture.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {

using namespace gda;
using namespace gda::control;
using namespace gda::control::fixture;

TEST(NativeConfirmationTest, ConfirmationStaysInsideTheProgram) {
  RecordingSink sink;
  InvocationService service({nullptr, nullptr, &sink});
  InvocationRequest request;
  request.instance_id = "inst-confirm-1";
  request.request_id = "req-confirm-1";
  request.program = R"({"steps":[{"confirm":true},{"confirm":false}]})";
  EXPECT_EQ(service.invoke(request).status, gcp::Status::ok);
  ASSERT_EQ(sink.call_count(), 1u);
  EXPECT_EQ(sink.requests().front().program, request.program);
}

TEST(NativeConfirmationTest, SinkDecisionIsReturnedWithoutRetry) {
  InvocationResult denied;
  denied.status = gcp::Status::needs_confirmation;
  denied.error = gcp::ErrorCode::confirmation_required;
  FixedSink sink(denied);
  InvocationService service({nullptr, nullptr, &sink});
  InvocationRequest request;
  request.request_id = "req-confirm-2";
  request.program = "{}";
  const auto result = service.invoke(request);
  EXPECT_EQ(result.status, denied.status);
  EXPECT_EQ(result.error, denied.error);
  EXPECT_EQ(sink.call_count(), 1u);
}

} // namespace
