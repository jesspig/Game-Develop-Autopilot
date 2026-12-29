#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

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

TEST(ControlInvocationTest, SanitizeCoversHyphenatedAndEscapedValues) {
  EXPECT_EQ(sanitize_text("x-api-key: abcdef&name=ok"),
            "x-api-key: [redacted]&name=ok");
  EXPECT_EQ(sanitize_text("Authorization: abcdef"),
            "Authorization: [redacted]");
  EXPECT_EQ(sanitize_text("{\"token\": \"ab\\u0031cd\"}"),
            "{\"token\": \"[redacted]\"}");
  EXPECT_EQ(sanitize_text("token_count=7"), "token_count=7");
}

TEST(ControlInvocationTest, ForwardsProgramVerbatim) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  FakeSink sink;
  sink.result.status = gcp::Status::ok;
  sink.result.payload = "value";
  InvocationService service(
      InvocationDeps{&clock, &probe, &sink});
  const std::string program = R"( {"steps":[{"verb":"get","key":"中文"}]} )";
  InvocationRequest request = fixture::make_request("r1", program);
  const InvocationResult result = service.invoke(request);
  EXPECT_EQ(result.status, gcp::Status::ok);
  EXPECT_EQ(sink.calls, 1);
  EXPECT_EQ(sink.last.program, program);
  EXPECT_EQ(sink.last.traceparent, request.traceparent);
  EXPECT_EQ(result.artifact.digest, fnv1a_hex("value"));
}

TEST(ControlInvocationTest, ExportTimeRejectsBeforeDispatch) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  probe.set(true);
  FakeSink sink;
  InvocationService service(
      InvocationDeps{&clock, &probe, &sink, nullptr, true});
  const InvocationResult result =
      service.invoke(fixture::make_request("r", "{}"));
  EXPECT_EQ(result.status, gcp::Status::error);
  EXPECT_EQ(result.error, gcp::ErrorCode::export_in_progress);
  EXPECT_EQ(sink.calls, 0);
  EXPECT_EQ(service.consume_new_errors("r"), 1);
  EXPECT_EQ(service.consume_new_errors("r"), 0);
}

TEST(ControlInvocationTest, DeferredDispatchCreatesJobOnce) {
  FixedClock clock(1000);
  JobService jobs;
  FakeSink sink;
  sink.result.status = gcp::Status::pending;
  sink.result.task_id = "task-1";
  InvocationService service({&clock, nullptr, &sink, &jobs});
  auto request = fixture::make_request("r2", "{}");
  request.deferred = true;
  const TaskKey key{request.instance_id, request.generation, sink.result.task_id};
  EXPECT_EQ(service.invoke(request).status, gcp::Status::pending);
  ASSERT_TRUE(jobs.advance(key, gcp::TaskState::running, 1001));
  EXPECT_EQ(service.invoke(request).status, gcp::Status::pending);
  const auto record = jobs.get(key);
  ASSERT_TRUE(record.has_value());
  EXPECT_EQ(record->state, gcp::TaskState::running);
}

TEST(ControlInvocationTest, ErrorsFollowOwnerAcrossRejectionAndSinkFailure) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  FakeSink sink;
  sink.result.status = gcp::Status::error;
  InvocationService service({&clock, &probe, &sink});
  auto request = fixture::make_request("same", "{}");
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
      InvocationDeps{&clock, &probe, &sink, &jobs, true});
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
      InvocationDeps{&clock, &probe, &sink, nullptr, true, &ledger});
  const InvocationResult missing = service.cancel("inst-1", 1, "missing");
  EXPECT_EQ(missing.status, gcp::Status::error);
  EXPECT_EQ(service.consume_new_errors("missing"), 1);
  EXPECT_EQ(service.consume_new_errors("missing"), 0);
  const LedgerOwner owner{31, "inst-1", 1};
  EXPECT_EQ(ledger.record_error(owner, "r"), 1);
  EXPECT_EQ(ledger.close_connection(31), 0u);
  EXPECT_EQ(ledger.consume_new_errors(owner, "r"), 0);
}

TEST(ControlInvocationTest, DependencyReconfigurationIsThreadSafe) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  FakeSink sink;
  InvocationService service(
      InvocationDeps{&clock, &probe, &sink, nullptr, true});
  std::atomic<bool> stop{false};
  std::thread writer([&] {
    std::size_t index = 0;
    while (!stop.load(std::memory_order_acquire)) {
      const std::string project = "project-" + std::to_string(index++);
      service.set_project_root_provider(
          [project] { return project; });
      service.set_desensitize(index % 2 == 0);
    }
  });
  for (std::size_t index = 0; index < 200; ++index) {
    EXPECT_EQ(service.invoke(fixture::make_request(
                  "r" + std::to_string(index), "{}")).status,
              gcp::Status::ok);
    service.record_error("err");
  }
  stop.store(true, std::memory_order_release);
  writer.join();
  EXPECT_EQ(sink.calls, 200);
}

TEST(ControlInvocationTest, CancelRequiresNonEmptyTaskOwner) {
  FixedClock clock(1000);
  StaticExportProbe probe;
  JobService jobs;
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  FakeSink sink;
  InvocationService service(
      InvocationDeps{&clock, &probe, &sink, &jobs, true});
  const TaskKey key = jobs.create("inst-1", 1, "task-ownerless").key;
  auto execution = std::make_shared<game_develop_autopilot::CommandQueue::Execution>();
  ASSERT_TRUE(jobs.bind_execution(key, queue, execution));
  const InvocationResult rejected = service.cancel(
      "inst-1", 1, "task-ownerless", LedgerOwner{9, "inst-1", 1}, "cancel-1");
  EXPECT_EQ(rejected.status, gcp::Status::error);
  EXPECT_EQ(rejected.error, gcp::ErrorCode::result_unknown);
  EXPECT_EQ(queue.stats().cancelled, 0u);
  EXPECT_TRUE(jobs.exists(key));
  const TaskOwner owner{9, "run-9", "proj-9", "req-9"};
  const TaskKey owned = jobs.create("inst-1", 1, "task-owned", 0, 1000, owner).key;
  ASSERT_TRUE(jobs.bind_execution(owned, queue, execution));
  EXPECT_EQ(service.cancel("inst-1", 1, "task-owned", LedgerOwner{9, "inst-1", 1},
                           "cancel-2", TaskOwner{}).status,
            gcp::Status::error);
  EXPECT_EQ(service.cancel("inst-1", 1, "task-owned", LedgerOwner{9, "inst-1", 1},
                           "cancel-3", TaskOwner{10, "run-10", "proj-other", "req-10"}).status,
            gcp::Status::error);
  EXPECT_TRUE(jobs.exists(owned));
}

TEST(ControlInvocationTest, ParamIntRequiresWholeNumericString) {
  const gcp::Params params = {{"generation", "12abc"}, {"cursor", "1e9"},
                              {"limit", "42"}, {"negative", "-3"},
                              {"huge", "9223372036854775808"}};
  EXPECT_EQ(param_int(params, "generation", 7), 7);
  EXPECT_EQ(param_int(params, "cursor", 9), 9);
  EXPECT_EQ(param_int(params, "limit", 0), 42);
  EXPECT_EQ(param_int(params, "negative", 0), -3);
  EXPECT_EQ(param_int(params, "huge", 5), 5);
  EXPECT_EQ(param_int(params, "absent", 6), 6);
}

} // namespace
