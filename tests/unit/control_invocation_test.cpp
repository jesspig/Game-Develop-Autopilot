#include <gtest/gtest.h>

#include <cstdint>
#include <string>

#include "core/control/catalog_service.hpp"
#include "core/control/control_types.hpp"
#include "core/control/invocation_service.hpp"
#include "core/control/job_service.hpp"
#include "core/control/request_ledger.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "support/control_fixture.hpp"

namespace {

using namespace gda::control;
using namespace gda::control::fixture;
namespace gcp = gda::gcp;

TEST(ControlInvocationTest, ResponseSanitizeCoversCaseAndValueShapes) {
  EXPECT_EQ(sanitize_text("Token=abc&name=ok"), "Token=[redacted]&name=ok");
  EXPECT_EQ(sanitize_text("API_KEY: sk-live-123"), "API_KEY: [redacted]");
  EXPECT_EQ(sanitize_text("{\"PassWord\": \"pw123\", \"name\": \"ok\"}"),
            "{\"PassWord\": \"[redacted]\", \"name\": \"ok\"}");
  EXPECT_EQ(sanitize_text("url?access_token=abc123&x=1"),
            "url?access_token=[redacted]&x=1");
  EXPECT_EQ(sanitize_text("name=visible&count=2"), "name=visible&count=2");
}

TEST(ControlInvocationTest, NormalizeParamsAndAliasResolution) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  CatalogService catalog = fixture::sample_catalog();
  FakeSink sink;
  sink.result.status = gcp::Status::ok;
  sink.result.payload = "value";
  InvocationService service(
      InvocationDeps{&clock, &probe, nullptr, &sink, &catalog, nullptr, true});
  InvocationRequest request = fixture::make_request("r1", "inspect_scene");
  request.params = gcp::Params{{"z", "1"},
                               {"a", "2"},
                               {"a", "1"},
                               {"confirm", "1"}};
  const InvocationResult result = service.invoke(request);
  EXPECT_EQ(result.status, gcp::Status::ok);
  EXPECT_EQ(sink.calls, 1);
  EXPECT_EQ(sink.last.tool, "scene.inspect");
  ASSERT_EQ(sink.last.params.size(), 3u);
  EXPECT_EQ(sink.last.params[0].key, "a");
  EXPECT_EQ(sink.last.params[0].value, "2");
  EXPECT_EQ(sink.last.params[1].key, "confirm");
  EXPECT_EQ(sink.last.params[1].value, "true");
  EXPECT_EQ(sink.last.params[2].key, "z");
  EXPECT_EQ(result.artifact.digest, fnv1a_hex("value"));
}

TEST(ControlInvocationTest, ExportTimeRejectsBeforeDispatch) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  probe.set(true);
  FakeSink sink;
  InvocationService service(
      InvocationDeps{&clock, &probe, nullptr, &sink, nullptr, nullptr, true});
  const InvocationResult result =
      service.invoke(fixture::make_request("r", "scene.inspect"));
  EXPECT_EQ(result.status, gcp::Status::error);
  EXPECT_EQ(result.error, gcp::ErrorCode::export_in_progress);
  EXPECT_EQ(sink.calls, 0);
  EXPECT_EQ(service.consume_new_errors("r"), 1);
  EXPECT_EQ(service.consume_new_errors("r"), 0);
}

TEST(ControlInvocationTest, HighRiskToolsDispatchWithConfirmArgument) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  StaticRiskProbe risk;
  risk.add("project.open");
  CatalogService catalog = fixture::sample_catalog();
  FakeSink sink;
  sink.result.status = gcp::Status::ok;
  sink.result.payload = "ok";
  InvocationService service(
      InvocationDeps{&clock, &probe, &risk, &sink, &catalog, nullptr, true});
  InvocationRequest request = fixture::make_request("r2", "project.open");
  request.params.push_back(gcp::Param{"confirm", "true"});
  const InvocationResult result = service.invoke(request);
  EXPECT_EQ(result.status, gcp::Status::ok);
  EXPECT_EQ(sink.calls, 1);
  EXPECT_EQ(sink.last.tool, "project.open");
  const std::string *confirm = gcp::find_param(sink.last.params, "confirm");
  ASSERT_NE(confirm, nullptr);
  EXPECT_EQ(*confirm, "true");
}
TEST(ControlInvocationTest, HighRiskToolDispatchesWithoutSecondGate) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  StaticRiskProbe risk;
  risk.add("project.open");
  CatalogService catalog = fixture::sample_catalog();
  FakeSink sink;
  sink.result.status = gcp::Status::ok;
  InvocationService service(
      InvocationDeps{&clock, &probe, &risk, &sink, &catalog, nullptr, true});
  InvocationRequest request = fixture::make_request("r4", "project.open");
  request.params.push_back(gcp::Param{"confirm", "true"});
  const InvocationResult result = service.invoke(request);
  EXPECT_EQ(result.status, gcp::Status::ok);
  EXPECT_EQ(sink.calls, 1);
}
TEST(ControlInvocationTest, ErrorsFollowOwnerAcrossRejectionAndSinkFailure) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  FakeSink sink;
  sink.result.status = gcp::Status::error;
  InvocationService service({&clock, &probe, nullptr, &sink});
  auto request = fixture::make_request("same", "scene.inspect");
  request.connection_id = 31;
  service.invoke(request);
  probe.set(true);
  request.connection_id = 32;
  service.invoke(request);
  auto &ledger = service.ledger();
  EXPECT_EQ(ledger.partition_count(), 2u);
  EXPECT_EQ(ledger.consume_new_errors({31, "inst-1", 2}, "same"), 0);
  EXPECT_EQ(ledger.consume_new_errors({31, "other", 1}, "same"), 0);
  EXPECT_EQ(ledger.consume_new_errors({31, "inst-1", 1}, "same"), 1);
  EXPECT_EQ(ledger.consume_new_errors({31, "inst-1", 1}, "same"), 0);
  ledger.close_connection(32);
  EXPECT_EQ(ledger.consume_new_errors({32, "inst-1", 1}, "same"), 0);
  EXPECT_EQ(service.consume_new_errors("same"), 0);
  EXPECT_EQ(ledger.partition_count(), 0u);
}

TEST(ControlInvocationTest, ErrorWindowExpiresAndBoundsDistinctIds) {
  FixedClock clock(1000);
  InvocationService service(InvocationDeps{&clock});
  service.record_error("");
  service.record_error("first");
  service.record_error("second");
  clock.set(1000 + RequestLedger::kTtlMs - 1);
  EXPECT_EQ(service.consume_new_errors("first"), 2);
  EXPECT_EQ(service.consume_new_errors("first"), 0);
  clock.set(1000 + RequestLedger::kTtlMs);
  EXPECT_EQ(service.consume_new_errors("second"), 0);
  for (std::size_t i = 0; i < RequestLedger::kRequestLimit + 8; ++i) {
    service.record_error(std::to_string(i));
  }
  std::size_t retained = 0;
  for (std::size_t i = 0; i < RequestLedger::kRequestLimit + 8; ++i) {
    retained += service.consume_new_errors(std::to_string(i));
  }
  EXPECT_EQ(retained, RequestLedger::kRequestLimit);
  EXPECT_EQ(service.ledger().partition_count(), 0u);
}

TEST(ControlInvocationTest, CancelAndErrorWatermark) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  JobService jobs;
  FakeSink sink;
  InvocationService service(
      InvocationDeps{&clock, &probe, nullptr, &sink, nullptr, &jobs, true});
  const InvocationResult missing =
      service.cancel("inst-1", 1, "task-9");
  EXPECT_EQ(missing.status, gcp::Status::error);
  EXPECT_EQ(missing.error, gcp::ErrorCode::task_not_found);
  EXPECT_EQ(service.consume_new_errors("task-9"), 1);
  jobs.create("inst-1", 1, "task-9", 0, 1000);
  const InvocationResult cancelled =
      service.cancel("inst-1", 1, "task-9");
  EXPECT_EQ(cancelled.status, gcp::Status::error);
  EXPECT_EQ(cancelled.error, gcp::ErrorCode::result_unknown);
  const std::optional<TaskRecord> record =
      jobs.get(TaskKey{"inst-1", 1, "task-9"});
  ASSERT_TRUE(record.has_value());
  EXPECT_EQ(record->state, gcp::TaskState::pending);
  EXPECT_TRUE(jobs.set_result(record->key, "done", 1001));
}
TEST(ControlInvocationTest, ErrorCountsLiveInLedgerAndClearOnDisconnect) {
  RequestLedger ledger;
  FixedClock clock(1000);
  StaticExportProbe probe;
  FakeSink sink;
  InvocationService service(
      InvocationDeps{&clock, &probe, nullptr, &sink, nullptr, nullptr, true, &ledger});
  const InvocationResult missing = service.cancel("inst-1", 1, "missing");
  EXPECT_EQ(missing.status, gcp::Status::error);
  EXPECT_EQ(service.consume_new_errors("missing"), 1);
  EXPECT_EQ(service.consume_new_errors("missing"), 0);
  const LedgerOwner owner{31, "inst-1", 1};
  EXPECT_EQ(ledger.record_error(owner, "r"), 1);
  EXPECT_EQ(ledger.close_connection(31), 0u);
  EXPECT_EQ(ledger.consume_new_errors(owner, "r"), 0);
}

} // namespace
