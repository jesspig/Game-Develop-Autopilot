#include <gtest/gtest.h>

#include <filesystem>
#include <system_error>

#include "core/control/log_stream.hpp"
#include "support/test_temp.hpp"

#include "support/source_tree.hpp"

#include <atomic>
#include <chrono>
#include <future>
#include <thread>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "composition/action_protocol.hpp"
#include "composition/godot_action_catalog.hpp"
#include "core/control/control_service.hpp"
#include "core/control/request_ledger.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "core/control/gcp_invocation_sink.hpp"
#include "core/control/invocation_service.hpp"
#include "core/export_guard.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "support/control_fixture.hpp"
#include "support/gcp_dispatcher_fixture.hpp"

namespace {

using namespace gda;
using namespace gda::control;
using namespace gda::control::fixture;

std::string read_contract_fixture(const std::string &name) {
  return gda_test::read_source(std::filesystem::path("tests/contract/fixtures") / name);
}

} // namespace

TEST(GcpDispatcherTest, EncodeDecodeRoundTripPreservesEnvelope) {
  gcp::GcpEnvelope request;
  request.v = gcp::kEnvelopeVersion;
  request.kind = gcp::Kind::request;
  request.id = "req-1";
  request.instance_id = "inst-1";
  request.method = "program.run";
  request.params = {{"program", R"({"steps":[{"verb":"get"}]})"}};
  request.trace.traceparent = fixture::make_traceparent(3);
  request.deadline_ms = gcp::kDefaultDeadlineMs;

  std::string text;
  ASSERT_TRUE(GcpDispatcher::encode(request, text));
  gcp::GcpEnvelope decoded;
  std::string error;
  ASSERT_TRUE(GcpDispatcher::decode(text, decoded, error)) << error;
  EXPECT_EQ(decoded.kind, gcp::Kind::request);
  EXPECT_EQ(decoded.id, "req-1");
  EXPECT_EQ(decoded.instance_id, "inst-1");
  EXPECT_EQ(decoded.method, "program.run");
  ASSERT_EQ(decoded.params.size(), 1u);
  ASSERT_NE(gcp::find_param(decoded.params, "program"), nullptr);
  EXPECT_EQ(*gcp::find_param(decoded.params, "program"), request.params.front().value);
  EXPECT_EQ(decoded.trace.traceparent, request.trace.traceparent);
  EXPECT_TRUE(gcp::validate_envelope(decoded).empty());
}

TEST(GcpDispatcherTest, HelloAndCapabilitiesAreServedByControlService) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");

  const DispatchResult hello =
      dispatcher.handle_frame(7, fixture::make_request_json("hello", "h1", "inst-1"));
  bool ok = false;
  const gcp::GcpEnvelope response = fixture::parse_response(hello.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(hello.state, DispatchState::terminal);
  EXPECT_EQ(response.kind, gcp::Kind::response);
  ASSERT_TRUE(response.request_id.has_value());
  EXPECT_EQ(*response.request_id, "h1");
  EXPECT_EQ(response.status, gcp::Status::ok);
  const std::string *body = gcp::find_param(response.params, "result");
  ASSERT_NE(body, nullptr);
  EXPECT_NE(body->find("capabilities"), std::string::npos);
  EXPECT_NE(body->find("program.run"), std::string::npos);

  const gcp::Params requested = {{"methods", "hello,program.run,unknown"},
                                 {"features", "program,trace,unknown"},
                                 {"protocol_version", "1"}};
  const DispatchResult caps = dispatcher.handle_frame(
      7, fixture::make_request_json("capabilities.get", "c1", "inst-1", requested));
  const gcp::GcpEnvelope caps_response =
      fixture::parse_response(caps.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(caps_response.status, gcp::Status::ok);
  const std::string *caps_body = gcp::find_param(caps_response.params, "result");
  ASSERT_NE(caps_body, nullptr);
  EXPECT_NE(caps_body->find("\"hello\""), std::string::npos);
  EXPECT_NE(caps_body->find("\"program.run\""), std::string::npos);
  EXPECT_EQ(caps_body->find("unknown"), std::string::npos);
}

TEST(GcpDispatcherTest, ConfirmArgumentPassesThroughProgramRun) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const gcp::Params params = {{"program", R"({"steps":[{"confirm":true}]})"}};
  const DispatchResult started = dispatcher.handle_frame(
      9, fixture::make_request_json("program.run", "call-1", "inst-1", params));
  bool ok = false;
  const gcp::GcpEnvelope response = fixture::parse_response(started.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);
  ASSERT_FALSE(sink.requests().empty());
  EXPECT_EQ(sink.requests().back().program, params.front().value);
}
TEST(GcpDispatcherTest, CallConfirmMethodIsAbsent) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  EXPECT_FALSE(gcp::is_known_method("call.confirm"));
  const DispatchResult rejected = dispatcher.handle_frame(
      9, fixture::make_request_json("call.confirm", "confirm-1", "inst-1",
                                    {{"request_id", "call-1"},
                                     {"nonce", "nonce-1"}}));
  bool ok = false;
  const gcp::GcpEnvelope response = fixture::parse_response(rejected.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::error);
  EXPECT_EQ(sink.call_count(), 0u);
}
TEST(GcpDispatcherTest, DeferredCallReportsPendingAndCreatesTask) {
  ControlService service;
  InvocationResult pending;
  pending.status = gcp::Status::pending;
  pending.task_id = "task-7";
  pending.payload = "pending";
  FixedSink sink(pending);
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const DispatchResult started = dispatcher.handle_frame(
      9, fixture::make_request_json("program.run", "call-2", "inst-1",
                                    {{"program", "{}"}}));
  bool ok = false;
  const gcp::GcpEnvelope pending_response =
      fixture::parse_response(started.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(pending_response.status, gcp::Status::pending);
  EXPECT_EQ(started.state, DispatchState::awaiting);
  ASSERT_TRUE(pending_response.task_id.has_value());
  EXPECT_EQ(*pending_response.task_id, "task-7");
  EXPECT_EQ(sink.call_count(), 1u);

  const DispatchResult fetched = dispatcher.handle_frame(
      9, fixture::make_request_json("task.get", "get-1", "inst-1",
                                    {{"task_id", "task-7"}}));
  const gcp::GcpEnvelope task_response =
      fixture::parse_response(fetched.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(task_response.status, gcp::Status::ok);
  const std::string *body = gcp::find_param(task_response.params, "result");
  ASSERT_NE(body, nullptr);
  EXPECT_NE(body->find("task-7"), std::string::npos);
}

TEST(GcpDispatcherTest, InflightValidationFailureReleasesSameOwner) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const LedgerOwner owner{9, "inst-1", 0};
  EXPECT_EQ(dispatcher.handle_frame(9, fixture::make_request_json(
      "program.run", "correct", "inst-1", {})).state, DispatchState::validation_failed);
  EXPECT_EQ(service.ledger().inflight_count(owner), 0u);
  EXPECT_EQ(dispatcher.handle_frame(9, fixture::make_request_json(
      "program.run", "correct", "inst-1", {{"program", "{}"}})).status, gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);
}

TEST(RequestLedgerTest, ReservationCompletionCannotResurrectClosedOwner) {
  RequestLedger ledger;
  const LedgerOwner owner{7, "inst-1", 1};
  ASSERT_TRUE(ledger.register_inflight(owner, "id", 1));
  ledger.close_connection(7);
  EXPECT_FALSE(ledger.complete(owner, "id", 2));
  EXPECT_EQ(ledger.partition_count(), 0u);
}

TEST(GcpDispatcherTest, InflightDuplicateCannotStealReservation) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const LedgerOwner owner{9, "inst-1", 0};
  const auto frame = fixture::make_request_json(
      "program.run", "race", "inst-1", {{"program", "{}"}});
  ASSERT_TRUE(service.ledger().register_inflight(owner, "race", SystemClock().now_ms()));
  EXPECT_EQ(dispatcher.handle_frame(9, frame).state, DispatchState::duplicate_rejected);
  EXPECT_EQ(service.ledger().inflight_count(owner), 1u);
  EXPECT_EQ(sink.call_count(), 0u);
  EXPECT_EQ(dispatcher.handle_frame(9, fixture::make_request_json(
      "program.run", "different", "inst-1", {{"program", "{}"}})).status,
      gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);
}

TEST(RequestLedgerTest, ReservationExpiresWithoutDuplicateRefresh) {
  RequestLedger ledger;
  const LedgerOwner owner{1, "a", 2};
  ASSERT_TRUE(ledger.register_inflight(owner, "id", 0));
  EXPECT_FALSE(ledger.register_inflight(owner, "id", RequestLedger::kTtlMs - 1));
  EXPECT_TRUE(ledger.register_inflight({1, "b", 2}, "id", 1));
  ASSERT_TRUE(ledger.register_inflight(owner, "id", RequestLedger::kTtlMs));
  ASSERT_TRUE(ledger.complete(owner, "id", RequestLedger::kTtlMs));
  EXPECT_FALSE(ledger.register_inflight(owner, "id", 2 * RequestLedger::kTtlMs - 1));
  EXPECT_TRUE(ledger.register_inflight(owner, "id", 2 * RequestLedger::kTtlMs));
}

TEST(GcpDispatcherTest, CancelCannotDiscardAnUninterruptibleResult) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  auto &jobs = service.jobs();
  const auto key = jobs.create("inst-1", 0, "busy").key;
  ASSERT_TRUE(jobs.advance(key, gcp::TaskState::running, SystemClock().now_ms()));
  const auto cancel = [&](const std::string &id) {
    return dispatcher.handle_frame(9, fixture::make_request_json(
        "task.cancel", id, "inst-1", {{"task_id", key.task_id}}));
  };
  EXPECT_EQ(cancel("attempt").error, gcp::ErrorCode::result_unknown);
  EXPECT_EQ(jobs.get(key)->state, gcp::TaskState::running);
  ASSERT_TRUE(jobs.set_result(key, "finished", SystemClock().now_ms()));
  EXPECT_EQ(cancel("late").error, gcp::ErrorCode::result_unknown);
  EXPECT_EQ(jobs.get(key)->result, "finished");
  for (const std::string method : {"task.get"}) {
    const auto result = dispatcher.handle_frame(9, fixture::make_request_json(
        method, method, "inst-1", {{"task_id", key.task_id}}));
    EXPECT_EQ(result.status, gcp::Status::ok);
    EXPECT_NE(result.response_text.find("succeeded"), std::string::npos);
    EXPECT_NE(result.response_text.find("finished"), std::string::npos);
  }
}

TEST(GcpDispatcherTest, ProductionRunningTaskSurvivesCancelAndWorkerShutdown) {
  using namespace game_develop_autopilot;
  CommandQueue queue;
  queue.drain();
  std::promise<void> entered, release;
  int calls = 0;
  auto execute = [&](const util::JsonValue &) {
    ++calls;
    entered.set_value();
    release.get_future().wait();
    return util::JsonValue::Parse(R"({"ok":true,"value":"finished"})");
  };
  ControlService service;
  std::atomic<int> releases{0};
  IpcWaiterSet workers;
  workers.open();
  GcpInvocationSink sink(execute, &workers,
                         &queue, &service.jobs(), [&] { ++releases; }, "inst-1");
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const auto started = dispatcher.handle_frame(9, fixture::make_request_json(
      "program.run", "start", "inst-1", {{"program", "{}"}}));
  std::thread canceller([&] {
    if (entered.get_future().wait_for(std::chrono::seconds(5)) == std::future_status::ready) {
      auto result = dispatcher.handle_frame(9, fixture::make_request_json(
          "task.cancel", "stop", "inst-1", {{"task_id", started.task_id}}));
      EXPECT_EQ(result.error, gcp::ErrorCode::result_unknown);
      dispatcher.close_connection(9);
      workers.cancel();
    } else {
      ADD_FAILURE() << "program did not start";
    }
    release.set_value();
  });
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (queue.stats().pending == 0 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  queue.drain();
  canceller.join();
  queue.close();
  workers.join();
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(releases.load(), 1);
  const auto record = service.jobs().get({"inst-1", 0, started.task_id});
  ASSERT_TRUE(record);
  EXPECT_EQ(record->state, gcp::TaskState::succeeded);
  EXPECT_NE(record->result.find("finished"), std::string::npos);
}

TEST(GcpDispatcherTest, ProductionFastCompletionKeepsObservedState) {
  ControlService service;
  const auto key = service.jobs().create("inst-1", 0, "fast").key;
  ASSERT_TRUE(service.jobs().set_result(key, "ok", SystemClock().now_ms()));
  InvocationResult accepted;
  accepted.task_id = key.task_id;
  accepted.status = gcp::Status::pending;
  FixedSink sink(accepted);
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const auto response = dispatcher.handle_frame(9, fixture::make_request_json(
      "program.run", "fast-call", "inst-1", {{"program", "{}"}}));
  EXPECT_EQ(response.state, DispatchState::awaiting);
  EXPECT_NE(response.response_text.find("succeeded"), std::string::npos);
  EXPECT_EQ(service.jobs().get(key)->result, "ok");
}

TEST(GcpDispatcherTest, ProductionCancellationBeforeSubmissionCannotRunLater) {
  game_develop_autopilot::CommandQueue queue;
  auto execution = std::make_shared<game_develop_autopilot::CommandQueue::Execution>();
  ControlService service;
  const auto key = service.jobs().create("inst-1", 0, "ready").key;
  ASSERT_TRUE(service.jobs().bind_execution(key, queue, execution));
  GcpDispatcher dispatcher(service, "inst-1");
  const auto response = dispatcher.handle_frame(9, fixture::make_request_json(
      "task.cancel", "cancel", "inst-1", {{"task_id", key.task_id}}));
  ASSERT_EQ(response.status, gcp::Status::ok);
  int calls = 0;
  auto late = queue.submit_tracked([&] { ++calls; }, execution.get());
  queue.drain();
  EXPECT_THROW(late.future.get(), std::runtime_error);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(service.jobs().get(key)->state, gcp::TaskState::cancelled);
}

TEST(GcpDispatcherTest, ProductionCancelStopsQueuedWorkAndReleasesOnce) {
  using namespace game_develop_autopilot;
  CommandQueue queue;
  queue.drain();
  int calls = 0;
  auto execute = [&](const util::JsonValue &) {
    ++calls;
    return util::JsonValue::Parse("{}");
  };
  ControlService service;
  std::atomic<int> releases{0};
  IpcWaiterSet workers;
  workers.open();
  GcpInvocationSink sink(execute, &workers,
                         &queue, &service.jobs(), [&] { ++releases; }, "inst-1");
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const auto started = dispatcher.handle_frame(9, fixture::make_request_json(
      "program.run", "start", "inst-1", {{"program", "{}"}}));
  EXPECT_EQ(started.status, gcp::Status::pending);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (queue.stats().pending == 0 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  EXPECT_EQ(queue.stats().pending, 1u);
  const auto cancel = [&](const std::string &id) {
    return dispatcher.handle_frame(9, fixture::make_request_json(
        "task.cancel", id, "inst-1", {{"task_id", started.task_id}}));
  };
  EXPECT_EQ(cancel("cancel").status, gcp::Status::ok);
  EXPECT_EQ(cancel("again").error, gcp::ErrorCode::result_unknown);
  dispatcher.close_connection(9);
  queue.drain();
  workers.join();
  EXPECT_EQ(releases.load(), 1);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(queue.stats().cancelled, 1u);
  const TaskKey key{"inst-1", 0, started.task_id};
  const auto record = service.jobs().get(key);
  ASSERT_TRUE(record);
  EXPECT_EQ(record->state, gcp::TaskState::cancelled);
  EXPECT_EQ(record->cancel_stage, gcp::CancelStage::completed);
  const auto foreign = dispatcher.handle_frame(10, fixture::make_request_json(
      "task.get", "foreign-get", "inst-1", {{"task_id", key.task_id}}));
  EXPECT_EQ(foreign.error, gcp::ErrorCode::task_not_found);
  const auto owned = dispatcher.handle_frame(9, fixture::make_request_json(
      "task.get", "owned-get", "inst-1", {{"task_id", key.task_id}}));
  EXPECT_NE(owned.response_text.find("cancelled"), std::string::npos);
  EXPECT_EQ(service.jobs().expire(record->updated_at_ms + record->ttl_ms), 1u);
}

TEST(GcpDispatcherTest, CancelErrorBelongsToCallingRequest) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  const auto frame = fixture::make_request_json(
      "task.cancel", "failed-cancel", "inst-1", {{"task_id", "absent"}});
  EXPECT_EQ(dispatcher.handle_frame(9, frame).error, gcp::ErrorCode::task_not_found);
  EXPECT_EQ(service.ledger().consume_new_errors({9, "inst-1", 0}, "failed-cancel"), 1);
  dispatcher.close_connection(9);
  EXPECT_EQ(service.ledger().partition_count(), 0u);
}

TEST(GcpDispatcherTest, PendingCallReservesIdThroughCompletionPerOwner) {
  ControlService service;
  InvocationResult pending;
  pending.status = gcp::Status::pending;
  pending.task_id = "pending-job";
  FixedSink sink(pending);
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const LedgerOwner owner{9, "inst-1", 0};
  const auto frame = fixture::make_request_json(
      "program.run", "retry", "inst-1", {{"program", "{}"}});
  ASSERT_EQ(dispatcher.handle_frame(9, frame).state, DispatchState::awaiting);
  EXPECT_EQ(service.ledger().inflight_count(owner), 0u);
  EXPECT_TRUE(dispatcher.was_written("retry"));
  EXPECT_EQ(dispatcher.handle_frame(9, frame).error, gcp::ErrorCode::result_unknown);
  ASSERT_TRUE(service.jobs().set_result({"inst-1", 0, "pending-job"}, "done", 100));
  EXPECT_EQ(dispatcher.handle_frame(9, frame).state, DispatchState::duplicate_rejected);
  EXPECT_EQ(sink.call_count(), 1u);
  EXPECT_EQ(dispatcher.handle_frame(10, frame).state, DispatchState::awaiting);
  dispatcher.close_connection(9);
  EXPECT_EQ(service.ledger().partition_count(), 1u);
  EXPECT_EQ(dispatcher.handle_frame(9, frame).state, DispatchState::awaiting);
  EXPECT_EQ(sink.call_count(), 3u);
}

TEST(GcpDispatcherTest, DuplicateRequestIsResultUnknownWithoutRedispatch) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string request =
      fixture::make_request_json("program.run", "call-3", "inst-1",
                                 {{"program", "{}"}});

  const DispatchResult first = dispatcher.handle_frame(9, request);
  bool ok = false;
  const gcp::GcpEnvelope first_response =
      fixture::parse_response(first.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(first_response.status, gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);

  const DispatchResult retry = dispatcher.handle_frame(9, request);
  const gcp::GcpEnvelope retry_response =
      fixture::parse_response(retry.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(retry.state, DispatchState::duplicate_rejected);
  EXPECT_EQ(retry_response.status, gcp::Status::error);
  EXPECT_EQ(retry_response.error, gcp::ErrorCode::result_unknown);
  EXPECT_EQ(sink.call_count(), 1u);
  EXPECT_TRUE(dispatcher.was_written("call-3"));
}

TEST(GcpDispatcherTest, SameRequestIdAcrossConnectionsIsNotDuplicate) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string request =
      fixture::make_request_json("program.run", "call-x", "inst-1",
                                 {{"program", "{}"}});

  const DispatchResult first = dispatcher.handle_frame(9, request);
  EXPECT_EQ(first.state, DispatchState::terminal);
  const DispatchResult other_connection = dispatcher.handle_frame(10, request);
  EXPECT_EQ(other_connection.state, DispatchState::terminal);
  EXPECT_EQ(sink.call_count(), 2u);
}

TEST(GcpDispatcherTest, ValidationFailureDoesNotBlockCorrectedRetry) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const std::string wrong =
      fixture::make_request_json("program.run", "call-y", "wrong-inst",
                                 {{"program", "{}"}});
  const DispatchResult rejected = dispatcher.handle_frame(9, wrong);
  EXPECT_EQ(rejected.state, DispatchState::validation_failed);
  EXPECT_EQ(sink.call_count(), 0u);
  const std::string corrected =
      fixture::make_request_json("program.run", "call-y", "inst-1",
                                 {{"program", "{}"}});
  const DispatchResult retry = dispatcher.handle_frame(9, corrected);
  EXPECT_EQ(retry.state, DispatchState::terminal);
  EXPECT_EQ(sink.call_count(), 1u);
}
TEST(GcpDispatcherTest, TokenStaysOutOfEnvelopeTraceAndErrors) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const std::string auth_frame = read_contract_fixture("auth_request.json");
  ASSERT_FALSE(auth_frame.empty());
  const DispatchResult ignored = dispatcher.handle_frame(11, auth_frame);
  EXPECT_EQ(ignored.state, DispatchState::auth_ignored);
  EXPECT_TRUE(ignored.response_text.empty());

  const gcp::Params params = {{"gda_token", "super-secret-token"},
                              {"features", "trace"}};
  const DispatchResult result = dispatcher.handle_frame(
      11, fixture::make_request_json("capabilities.get", "l2", "inst-1", params));
  bool ok = false;
  const gcp::GcpEnvelope response = fixture::parse_response(result.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::ok);
  EXPECT_EQ(result.response_text.find("super-secret-token"), std::string::npos);
  EXPECT_NE(response.trace.traceparent.find("00-"), std::string::npos);
}

TEST(GcpDispatcherTest, ProgramPreservesNumericValues) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const gcp::Params params = {{"program", R"({"steps":[{"value":7}]})"}};
  const DispatchResult result = dispatcher.handle_frame(
      11, fixture::make_request_json("program.run", "call-token", "inst-1",
                                     params));
  bool ok = false;
  const gcp::GcpEnvelope response = fixture::parse_response(result.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::ok);
  ASSERT_EQ(sink.requests().size(), 1u);
  EXPECT_EQ(sink.requests().front().program, params.front().value);
  EXPECT_EQ(game_develop_autopilot::util::JsonValue::Parse(sink.requests().front().program)
                .At("steps")[0].At("value").GetInt(), 7);
}

TEST(GcpDispatcherTest, EventOutboxEnforcesHardLimitAndBackpressure) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  for (std::size_t index = 0; index < GcpDispatcher::kEventOutboxHardLimit;
       ++index) {
    ASSERT_TRUE(dispatcher.publish_event("task.updated", "payload", 13));
  }
  EXPECT_EQ(dispatcher.pending_events(), GcpDispatcher::kEventOutboxHardLimit);
  EXPECT_EQ(dispatcher.event_pressure(), gcp::Backpressure::hard);
  EXPECT_FALSE(dispatcher.publish_event("task.updated", "overflow", 13));
  EXPECT_EQ(dispatcher.pending_events(), GcpDispatcher::kEventOutboxHardLimit);

  const std::vector<OutboxEntry> events = dispatcher.drain_events();
  ASSERT_EQ(events.size(), GcpDispatcher::kEventOutboxHardLimit);
  EXPECT_EQ(dispatcher.event_pressure(), gcp::Backpressure::none);
  bool ok = false;
  const gcp::GcpEnvelope event = fixture::parse_response(events.front().frame, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(event.kind, gcp::Kind::event);
  EXPECT_EQ(event.seq, 1u);
}

TEST(GcpDispatcherTest, DecodeRejectsWrappedEnvelopeVersion) {
  gcp::GcpEnvelope decoded;
  std::string error;
  const std::string frame =
      R"({"v":4294967297,"kind":"request","id":"req-v","instance_id":"inst-1","method":"hello"})";
  EXPECT_FALSE(GcpDispatcher::decode(frame, decoded, error));
  EXPECT_FALSE(error.empty());
}

TEST(GcpDispatcherTest, EventsResumeRejectsForeignConnectionSubscription) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  ASSERT_TRUE(dispatcher.publish_event("task.updated", "first", 21));
  bool ok = false;
  const DispatchResult subscribed = dispatcher.handle_frame(
      21, fixture::make_request_json("events.subscribe", "sub-1", "inst-1",
                                     {{"cursor", "0"}}));
  const gcp::GcpEnvelope sub_response = fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(sub_response.status, gcp::Status::ok);
  const std::string *sub_body = gcp::find_param(sub_response.params, "result");
  ASSERT_NE(sub_body, nullptr);
  const std::size_t marker = sub_body->find("sub-");
  ASSERT_NE(marker, std::string::npos);
  const std::size_t end = sub_body->find('"', marker);
  const std::string subscription_id =
      sub_body->substr(marker, end == std::string::npos ? std::string::npos : end - marker);

  const DispatchResult foreign = dispatcher.handle_frame(
      22, fixture::make_request_json("events.resume", "resume-foreign", "inst-1",
                                     {{"limit", "10"}, {"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope foreign_response = fixture::parse_response(foreign.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(foreign_response.status, gcp::Status::error);

  const DispatchResult owned = dispatcher.handle_frame(
      21, fixture::make_request_json("events.resume", "resume-owned", "inst-1",
                                     {{"limit", "10"}, {"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope owned_response = fixture::parse_response(owned.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(owned_response.status, gcp::Status::ok);
  const std::string *owned_body = gcp::find_param(owned_response.params, "result");
  ASSERT_NE(owned_body, nullptr);
  EXPECT_NE(owned_body->find("\"delivered\":1"), std::string::npos);
}

TEST(GcpDispatcherTest, EventsUnsubscribeRejectsForeignConnectionSubscription) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  ASSERT_TRUE(dispatcher.publish_event("task.updated", "first", 31));
  bool ok = false;
  const DispatchResult subscribed = dispatcher.handle_frame(
      31, fixture::make_request_json("events.subscribe", "sub-1", "inst-1",
                                     {{"cursor", "0"}}));
  const gcp::GcpEnvelope sub_response = fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(sub_response.status, gcp::Status::ok);
  const std::string *sub_body = gcp::find_param(sub_response.params, "result");
  ASSERT_NE(sub_body, nullptr);
  const std::size_t marker = sub_body->find("sub-");
  ASSERT_NE(marker, std::string::npos);
  const std::size_t end = sub_body->find('"', marker);
  const std::string subscription_id =
      sub_body->substr(marker, end == std::string::npos ? std::string::npos : end - marker);

  const DispatchResult foreign = dispatcher.handle_frame(
      32, fixture::make_request_json("events.unsubscribe", "unsub-foreign", "inst-1",
                                     {{"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope foreign_response = fixture::parse_response(foreign.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(foreign_response.status, gcp::Status::error);

  const DispatchResult owned = dispatcher.handle_frame(
      31, fixture::make_request_json("events.unsubscribe", "unsub-owned", "inst-1",
                                     {{"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope owned_response = fixture::parse_response(owned.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(owned_response.status, gcp::Status::ok);
  const std::string *owned_body = gcp::find_param(owned_response.params, "result");
  ASSERT_NE(owned_body, nullptr);
  EXPECT_NE(owned_body->find("\"removed\":true"), std::string::npos);
}

TEST(GcpDispatcherTest, EventsSubscribeAndResumeDeliverEnvelopes) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  ASSERT_TRUE(dispatcher.publish_event("task.updated", "first", 21));
  ASSERT_TRUE(dispatcher.publish_event("task.updated", "second", 21));

  const DispatchResult subscribed = dispatcher.handle_frame(
      21, fixture::make_request_json("events.subscribe", "sub-1", "inst-1",
                                     {{"cursor", "0"}, {"event_type", "task.updated"}}));
  bool ok = false;
  const gcp::GcpEnvelope sub_response =
      fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(sub_response.status, gcp::Status::ok);
  const std::string *sub_body = gcp::find_param(sub_response.params, "result");
  ASSERT_NE(sub_body, nullptr);
  EXPECT_NE(sub_body->find("sub-"), std::string::npos);
  dispatcher.drain_events();

  std::string subscription_id;
  const std::size_t marker = sub_body->find("sub-");
  if (marker != std::string::npos) {
    const std::size_t end = sub_body->find('"', marker);
    subscription_id = sub_body->substr(marker, end == std::string::npos
                                                   ? std::string::npos
                                                   : end - marker);
  }
  ASSERT_FALSE(subscription_id.empty());
  const DispatchResult resumed = dispatcher.handle_frame(
      21, fixture::make_request_json(
              "events.resume", "resume-1", "inst-1",
              {{"limit", "10"}, {"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope resume_response =
      fixture::parse_response(resumed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(resume_response.status, gcp::Status::ok);
  EXPECT_EQ(dispatcher.pending_events(), 2u);
}

TEST(GcpDispatcherTest, EventsResumeTruncatesUnderHardBackpressure) {
  ControlService service;
  service.events().set_limits(2, 4);
  GcpDispatcher dispatcher(service, "inst-1");
  bool ok = false;
  const DispatchResult subscribed = dispatcher.handle_frame(
      21, fixture::make_request_json("events.subscribe", "sub-1", "inst-1",
                                      {{"cursor", "0"},
                                       {"event_type", "task.updated"}}));
  const gcp::GcpEnvelope sub_response = fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(sub_response.status, gcp::Status::ok);
  const std::string *sub_body = gcp::find_param(sub_response.params, "result");
  ASSERT_NE(sub_body, nullptr);
  const std::size_t marker = sub_body->find("sub-");
  ASSERT_NE(marker, std::string::npos);
  const std::size_t end_quote = sub_body->find('"', marker);
  const std::string subscription_id = sub_body->substr(
      marker, end_quote == std::string::npos ? std::string::npos : end_quote - marker);
  for (std::size_t index = 0; index < 6; ++index) {
    service.events().publish("inst-1", "task.updated", std::to_string(index));
  }
  ASSERT_EQ(service.events().pending_for(subscription_id), 6u);
  const DispatchResult resumed = dispatcher.handle_frame(
      21, fixture::make_request_json(
              "events.resume", "resume-1", "inst-1",
              {{"limit", "2"}, {"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope resume_response = fixture::parse_response(resumed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(resume_response.status, gcp::Status::ok);
  const std::string *resume_body = gcp::find_param(resume_response.params, "result");
  ASSERT_NE(resume_body, nullptr);
  EXPECT_NE(resume_body->find("backpressure_truncated"), std::string::npos);
  EXPECT_NE(resume_body->find("\"delivered\":2"), std::string::npos);
  EXPECT_EQ(service.events().pending_for(subscription_id), 4u);
}

TEST(GcpDispatcherTest, EventsResumeRejectsNegativeAndExcessiveLimit) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  service.events().publish("inst-1", "task.updated", "1");
  bool ok = false;
  const auto subscribed = dispatcher.handle_frame(
      21, fixture::make_request_json("events.subscribe", "sub-1", "inst-1",
                                     {{"cursor", "0"}}));
  const gcp::GcpEnvelope sub_response = fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  const std::string *body = gcp::find_param(sub_response.params, "result");
  ASSERT_NE(body, nullptr);
  const std::size_t marker = body->find("sub-");
  ASSERT_NE(marker, std::string::npos);
  const std::size_t end_quote = body->find('"', marker);
  const std::string subscription_id = body->substr(
      marker, end_quote == std::string::npos ? std::string::npos : end_quote - marker);
  for (const char *limit : {"-1", "0", "9999"}) {
    const auto resumed = dispatcher.handle_frame(
        21, fixture::make_request_json(
                "events.resume", std::string("resume-bad-") + limit, "inst-1",
                {{"limit", limit}, {"subscription_id", subscription_id}}));
    EXPECT_EQ(resumed.status, gcp::Status::error) << limit;
    EXPECT_EQ(resumed.state, DispatchState::validation_failed) << limit;
  }
  EXPECT_EQ(dispatcher.pending_events(), 0u);
  EXPECT_EQ(service.events().pending_for(subscription_id), 1u);
}

TEST(GcpDispatcherTest, SetSinkNullClearsInvocationSink) {
  ControlService service;
  gda::control::fixture::FakeSink sink;
  sink.result.status = gcp::Status::ok;
  sink.result.payload = "done";
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  EXPECT_EQ(service.invocation().invoke(
                gda::control::fixture::make_request("r1", "{}")).status,
            gcp::Status::ok);
  dispatcher.set_sink(nullptr);
  const gda::control::InvocationResult rejected =
      service.invocation().invoke(gda::control::fixture::make_request("r2", "{}"));
  EXPECT_EQ(rejected.status, gcp::Status::error);
  EXPECT_NE(rejected.error_message.find("no dispatch sink"), std::string::npos);
}

TEST(GcpDispatcherTest, EventsUnsubscribeReleasesSubscription) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  ASSERT_TRUE(dispatcher.publish_event("task.updated", "first", 21));
  const DispatchResult subscribed = dispatcher.handle_frame(
      21, fixture::make_request_json("events.subscribe", "sub-1", "inst-1",
                                     {{"cursor", "0"}}));
  bool ok = false;
  const gcp::GcpEnvelope sub_response =
      fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(sub_response.status, gcp::Status::ok);
  const std::string *sub_body = gcp::find_param(sub_response.params, "result");
  ASSERT_NE(sub_body, nullptr);
  const std::size_t marker = sub_body->find("sub-");
  ASSERT_NE(marker, std::string::npos);
  const std::size_t end = sub_body->find('"', marker);
  const std::string subscription_id = sub_body->substr(
      marker, end == std::string::npos ? std::string::npos : end - marker);

  const DispatchResult removed = dispatcher.handle_frame(
      21, fixture::make_request_json(
              "events.unsubscribe", "unsub-1", "inst-1",
              {{"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope remove_response =
      fixture::parse_response(removed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(remove_response.status, gcp::Status::ok);
  const std::string *remove_body =
      gcp::find_param(remove_response.params, "result");
  ASSERT_NE(remove_body, nullptr);
  EXPECT_NE(remove_body->find("\"removed\":true"), std::string::npos);

  const DispatchResult resumed = dispatcher.handle_frame(
      21, fixture::make_request_json(
              "events.resume", "resume-2", "inst-1",
              {{"limit", "10"}, {"subscription_id", subscription_id}}));
  const gcp::GcpEnvelope resume_response =
      fixture::parse_response(resumed.response_text, ok);
  ASSERT_TRUE(ok);
  const std::string *resume_body =
      gcp::find_param(resume_response.params, "result");
  ASSERT_NE(resume_body, nullptr);
  EXPECT_NE(resume_body->find("\"delivered\":0"), std::string::npos);
}

TEST(GcpDispatcherTest, ValidationRejectsVersionInstanceAndMalformedFrames) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");

  gcp::GcpEnvelope wrong_version;
  std::string error;
  ASSERT_TRUE(GcpDispatcher::decode(
      fixture::make_request_json("hello", "v1", "inst-1"), wrong_version, error));
  wrong_version.v = 2;
  std::string wrong_text;
  ASSERT_TRUE(GcpDispatcher::encode(wrong_version, wrong_text));
  const DispatchResult version_result = dispatcher.handle_frame(5, wrong_text);
  bool ok = false;
  const gcp::GcpEnvelope version_response =
      fixture::parse_response(version_result.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(version_response.error, gcp::ErrorCode::unsupported_version);

  const DispatchResult instance_result = dispatcher.handle_frame(
      5, fixture::make_request_json("hello", "i1", "other-instance"));
  const gcp::GcpEnvelope instance_response =
      fixture::parse_response(instance_result.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(instance_response.error, gcp::ErrorCode::instance_mismatch);

  const DispatchResult malformed =
      dispatcher.handle_frame(5, fixture::make_invalid_json());
  const gcp::GcpEnvelope malformed_response =
      fixture::parse_response(malformed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(malformed.state, DispatchState::decode_failed);
  EXPECT_EQ(malformed_response.error, gcp::ErrorCode::result_unknown);
  EXPECT_FALSE(malformed_response.trace.traceparent.empty());
}

TEST(GcpDispatcherTest, ExportBlocksProgramRunAndConfirmArgumentSurvives) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  const gcp::Params params = {{"program", R"({"steps":[{"confirm":true}]})"}};
  game_develop_autopilot::ExportState export_state;
  {
    game_develop_autopilot::ExportState::Scope scope(export_state);
    const DispatchResult blocked = dispatcher.handle_frame(
        9, fixture::make_request_json("program.run", "call-1", "inst-1", params));
    bool ok = false;
    const gcp::GcpEnvelope response = fixture::parse_response(blocked.response_text, ok);
    ASSERT_TRUE(ok);
    EXPECT_EQ(response.status, gcp::Status::error);
    EXPECT_EQ(response.error, gcp::ErrorCode::export_in_progress);
    EXPECT_EQ(sink.call_count(), 0u);
  }
  const DispatchResult retried = dispatcher.handle_frame(
      9, fixture::make_request_json("program.run", "call-2", "inst-1", params));
  bool ok = false;
  const gcp::GcpEnvelope accepted = fixture::parse_response(retried.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(accepted.status, gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);
  EXPECT_EQ(sink.requests().back().program, params.front().value);
}
TEST(GcpDispatcherTest, ExportBlocksProgramRunWithoutChallenge) {
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  game_develop_autopilot::ExportState export_state;
  game_develop_autopilot::ExportState::Scope scope(export_state);
  const DispatchResult result = dispatcher.handle_frame(
      9, fixture::make_request_json("program.run", "call-1", "inst-1",
                                    {{"program", "{}"}}));
  bool ok = false;
  const gcp::GcpEnvelope response = fixture::parse_response(result.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::error);
  EXPECT_EQ(response.error, gcp::ErrorCode::export_in_progress);
  EXPECT_EQ(sink.call_count(), 0u);
}
TEST(RequestLedgerTest, DispatchCapacityReclaimedByDisconnect) {
  RequestLedger ledger;
  const LedgerOwner owner{55, "inst-1", 1};
  for (std::size_t index = 0; index < RequestLedger::kRequestLimit; ++index) {
    ASSERT_TRUE(ledger.register_inflight(
        owner, "req-" + std::to_string(index), 1000));
  }
  EXPECT_FALSE(ledger.register_inflight(owner, "overflow", 1000));
  ledger.close_connection(55);
  EXPECT_TRUE(ledger.register_inflight(owner, "after-disconnect", 1000));
  EXPECT_EQ(ledger.inflight_count(owner), 1u);
}

TEST(GcpDispatcherTest, CloseConnectionDropsSubscriptionAndRequiresResubscribe) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  ASSERT_TRUE(dispatcher.publish_event("task.updated", "first", 41));
  bool ok = false;
  const DispatchResult subscribed = dispatcher.handle_frame(
      41, fixture::make_request_json("events.subscribe", "sub-a", "inst-1",
                                     {{"cursor", "0"},
                                      {"event_type", "task.updated"}}));
  const gcp::GcpEnvelope response =
      fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  ASSERT_EQ(response.status, gcp::Status::ok);
  const std::string *body = gcp::find_param(response.params, "result");
  ASSERT_NE(body, nullptr);
  const std::size_t marker = body->find("sub-");
  ASSERT_NE(marker, std::string::npos);
  const std::string id = body->substr(
      marker, body->find('"', marker) == std::string::npos
                  ? std::string::npos
                  : body->find('"', marker) - marker);
  EXPECT_EQ(service.events().pending_for(id), 1u);

  dispatcher.close_connection(41);
  EXPECT_EQ(service.events().pending_for(id), 0u);
  const DispatchResult stale = dispatcher.handle_frame(
      41, fixture::make_request_json(
              "events.resume", "resume-a", "inst-1",
              {{"subscription_id", id}, {"limit", "10"}}));
  const gcp::GcpEnvelope stale_response =
      fixture::parse_response(stale.response_text, ok);
  ASSERT_TRUE(ok);
  const std::string *stale_body =
      gcp::find_param(stale_response.params, "result");
  ASSERT_NE(stale_body, nullptr);
  EXPECT_NE(stale_body->find("\"delivered\":0"), std::string::npos);

  const DispatchResult again = dispatcher.handle_frame(
      42, fixture::make_request_json("events.subscribe", "sub-b", "inst-1",
                                     {{"cursor", "0"}}));
  const gcp::GcpEnvelope again_response =
      fixture::parse_response(again.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(again_response.status, gcp::Status::ok);
  const std::string *again_body =
      gcp::find_param(again_response.params, "result");
  ASSERT_NE(again_body, nullptr);
  EXPECT_NE(again_body->find("sub-"), std::string::npos);
}

TEST(GcpDispatcherTest, LogStreamSubscribeAndCloseConnection) {
  const auto root = gda_test::test_temp_root() / "gcp-log-stream-sub";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root, ec);
  gda::control::LogStream stream(root.string());
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  dispatcher.set_log_stream(&stream);
  bool ok = false;
  const DispatchResult subscribed = dispatcher.handle_frame(
      91, fixture::make_request_json("log.subscribe", "sub-log-1", "inst-1",
                                     {{"source", "all"}, {"severity", "all"}}));
  const gcp::GcpEnvelope response =
      fixture::parse_response(subscribed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::ok);
  const std::string *body = gcp::find_param(response.params, "result");
  ASSERT_NE(body, nullptr);
  EXPECT_NE(body->find("log-91"), std::string::npos);
  EXPECT_EQ(stream.subscription_count(), 1u);

  dispatcher.close_connection(91);
  EXPECT_EQ(stream.subscription_count(), 0u);
  const DispatchResult unsubscribed = dispatcher.handle_frame(
      92, fixture::make_request_json("log.unsubscribe", "unsub-log-1", "inst-1", {}));
  const gcp::GcpEnvelope uresponse =
      fixture::parse_response(unsubscribed.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(uresponse.status, gcp::Status::ok);
  std::filesystem::remove_all(root, ec);
}

TEST(GcpDispatcherTest, DeadlineExpiresRunningSubmissionWhenCancelFails) {
  using namespace game_develop_autopilot;
  CommandQueue queue;
  std::atomic<bool> pump_stop{false};
  std::thread pump([&] {
    while (!pump_stop.load(std::memory_order_relaxed)) {
      queue.drain();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });
  std::promise<void> entered, release;
  auto execute = [&](const util::JsonValue &) {
    entered.set_value();
    release.get_future().wait();
    return util::JsonValue::Parse(R"({"ok":true})");
  };
  ControlService service;
  std::atomic<int> releases{0};
  IpcWaiterSet workers;
  workers.open();
  GcpInvocationSink sink(execute, &workers, &queue, &service.jobs(),
                         [&] { ++releases; }, "inst-1");
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  gcp::GcpEnvelope request;
  request.v = gcp::kEnvelopeVersion;
  request.kind = gcp::Kind::request;
  request.id = "expire-1";
  request.instance_id = "inst-1";
  request.method = "program.run";
  request.params = {{"program", "{}"}};
  request.trace.traceparent = fixture::make_traceparent(3);
  request.deadline_ms = 250;
  std::string encoded;
  ASSERT_TRUE(GcpDispatcher::encode(request, encoded));
  const DispatchResult started = dispatcher.handle_frame(9, encoded);
  ASSERT_EQ(started.status, gcp::Status::pending) << started.error_message;
  ASSERT_EQ(entered.get_future().wait_for(std::chrono::seconds(3)),
            std::future_status::ready);
  queue.close();
  const TaskKey key{"inst-1", 0, started.task_id};
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
  bool expired = false;
  while (std::chrono::steady_clock::now() < deadline) {
    const auto record = service.jobs().get(key);
    if (record && record->state == gcp::TaskState::failed &&
        record->error == gcp::ErrorCode::main_thread_timeout) {
      expired = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  release.set_value();
  workers.join();
  pump_stop.store(true, std::memory_order_relaxed);
  pump.join();
  EXPECT_TRUE(expired);
  EXPECT_EQ(queue.stats().cancelled, 0u);
}

TEST(GcpDispatcherTest, DecodeRejectsNegativeSeq) {
  gcp::GcpEnvelope decoded;
  std::string error;
  const std::string frame =
      R"({"v":1,"kind":"event","id":"e-1","instance_id":"inst-1","seq":-1,"event_type":"task.updated"})";
  EXPECT_FALSE(GcpDispatcher::decode(frame, decoded, error));
  EXPECT_NE(error.find("seq"), std::string::npos);
}

TEST(GcpDispatcherTest, CapabilitiesGetRejectsMalformedProtocolVersion) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  for (const std::string version : {"1garbage", "4294967297", "2147483648",
                                    "not-a-number", ""}) {
    const DispatchResult result = dispatcher.handle_frame(
        7, fixture::make_request_json("capabilities.get", "c-bad", "inst-1",
                                      {{"protocol_version", version}}));
    EXPECT_EQ(result.state, DispatchState::validation_failed) << version;
    EXPECT_EQ(result.error, gcp::ErrorCode::unsupported_version) << version;
  }
}

TEST(GcpDispatcherTest, HandleFrameValidatesIdBeforeLedgerReservation) {
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  bool ok = false;
  const DispatchResult empty_id = dispatcher.handle_frame(
      9, fixture::make_request_json("hello", "", "inst-1"));
  EXPECT_EQ(empty_id.state, DispatchState::validation_failed);
  EXPECT_EQ(empty_id.error, gcp::ErrorCode::result_unknown);
  const gcp::GcpEnvelope empty_response =
      fixture::parse_response(empty_id.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(empty_response.request_id, std::string("unknown"));
  const DispatchResult long_id = dispatcher.handle_frame(
      9, fixture::make_request_json("hello", std::string(gcp::kMaxIdLength + 10, 'x'),
                                    "inst-1"));
  EXPECT_EQ(long_id.state, DispatchState::validation_failed);
  EXPECT_EQ(long_id.error, gcp::ErrorCode::result_unknown);
  const gcp::GcpEnvelope long_response =
      fixture::parse_response(long_id.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_LE(long_response.id.size(), gcp::kMaxIdLength);
  EXPECT_LE(long_response.request_id->size(), gcp::kMaxIdLength);
}

TEST(GcpDispatcherTest, WorkerExceptionEnvelopeSatisfiesProtocolValidation) {
  gcp::GcpEnvelope request;
  request.id = std::string(gcp::kMaxIdLength + 10, 'x');
  request.instance_id = "inst-1";
  request.method = "program.run";
  request.client_run_id = "run-1";
  request.client_project = "proj-1";
  const gcp::GcpEnvelope envelope =
      game_develop_autopilot::GcpInvocationSink::worker_exception_envelope(
          request, "task-1", "inst-1");
  EXPECT_TRUE(gcp::validate_envelope(envelope).empty());
  EXPECT_EQ(envelope.v, gcp::kEnvelopeVersion);
  EXPECT_EQ(envelope.kind, gcp::Kind::response);
  EXPECT_EQ(envelope.method, "program.run");
  EXPECT_EQ(envelope.client_run_id, "run-1");
  EXPECT_EQ(envelope.client_project, "proj-1");
  EXPECT_TRUE(gcp::valid_traceparent(envelope.trace.traceparent));
  EXPECT_EQ(envelope.status, gcp::Status::error);
  EXPECT_EQ(envelope.error, gcp::ErrorCode::result_unknown);
  EXPECT_LE(envelope.id.size(), gcp::kMaxIdLength);
}

TEST(GcpDispatcherTest, ActionGateRejectsUnconfirmedWritesWithoutSideEffects) {
  using game_develop_autopilot::composition::actions::Catalog;
  using game_develop_autopilot::composition::actions::parse_catalog;
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  Catalog catalog;
  std::string error;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [{
      "name": "Write", "description": "Write", "read_only": false,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "plain", "description": "Plain", "target_required": true,
        "input_schema": {"type": "object", "properties": {"value": {"type": "string"}},
                         "required": ["value"], "additionalProperties": false}}]}]
  })json";
  ASSERT_TRUE(parse_catalog(game_develop_autopilot::util::JsonValue::Parse(catalog_text),
                            catalog, error)) << error;
  dispatcher.set_action_gate([&](const game_develop_autopilot::util::JsonValue &step,
                                 bool exporting, std::string &gate_error) {
    game_develop_autopilot::composition::actions::Binding binding;
    return game_develop_autopilot::composition::actions::backend_gate_code(
        catalog, catalog.backend, step, binding, gate_error, exporting);
  });
  bool exporting = false;
  dispatcher.set_export_check([&]() { return exporting; });
  bool ok = false;
  const auto send = [&](const std::string &id, const std::string &program) {
    return dispatcher.handle_frame(9, fixture::make_request_json("program.run", id,
                                                                "inst-1", {{"program", program}}));
  };
  const std::string unconfirmed = R"json({"steps":[{"action":"Write","target":"n",
    "args":{"value":"1"}}]})json";
  const DispatchResult rejected = send("g1", unconfirmed);
  EXPECT_EQ(rejected.error, gcp::ErrorCode::confirmation_required);
  const gcp::GcpEnvelope response = fixture::parse_response(rejected.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::needs_confirmation);
  ASSERT_NE(gcp::find_param(response.params, "result"), nullptr);
  EXPECT_NE(gcp::find_param(response.params, "result")->find("needs_confirmation"),
            std::string::npos);
  EXPECT_EQ(sink.call_count(), 0u);
  const std::string forged = R"json({"steps":[{"action":"Write","confirm":false,
    "flags":["confirm=true"],"extensions":{"confirm":true},"needs_confirm":true,
    "target":"n","args":{"value":"1"}}]})json";
  EXPECT_EQ(send("g2", forged).error,
            gcp::ErrorCode::confirmation_required);
  EXPECT_EQ(sink.call_count(), 0u);
  const std::string unknown = R"json({"steps":[{"action":"Missing"}]})json";
  EXPECT_EQ(send("g3", unknown).error, gcp::ErrorCode::unknown_action);
  exporting = true;
  const std::string confirmed = R"json({"steps":[{"action":"Write","confirm":true,
    "target":"n","args":{"value":"1"}}]})json";
  EXPECT_EQ(send("g4", confirmed).error,
            gcp::ErrorCode::export_in_progress);
  EXPECT_EQ(sink.call_count(), 0u);
  exporting = false;
  const DispatchResult allowed = send("g5", confirmed);
  EXPECT_EQ(allowed.error, gcp::ErrorCode::none);
  EXPECT_EQ(allowed.status, gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);
}

TEST(GcpDispatcherTest, ExportRefusalResumesWithoutRestart) {
  using game_develop_autopilot::composition::actions::Catalog;
  using game_develop_autopilot::composition::actions::parse_catalog;
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  Catalog catalog;
  std::string error;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "optional", "sensitive_dimensions": [],
    "actions": [{
      "name": "Write", "description": "Write", "read_only": false,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "plain", "description": "Plain", "target_required": false,
        "input_schema": {"type": "object", "properties": {"value": {"type": "string"}},
                         "required": ["value"], "additionalProperties": false}}]}]
  })json";
  ASSERT_TRUE(parse_catalog(game_develop_autopilot::util::JsonValue::Parse(catalog_text),
                            catalog, error)) << error;
  game_develop_autopilot::ExportState state;
  dispatcher.set_export_check([&]() { return state.exporting(); });
  dispatcher.set_action_gate([&](const game_develop_autopilot::util::JsonValue &step,
                                 bool exporting, std::string &gate_error) {
    game_develop_autopilot::composition::actions::Binding binding;
    return game_develop_autopilot::composition::actions::backend_gate_code(
        catalog, catalog.backend, step, binding, gate_error, exporting);
  });
  const std::string confirmed = R"json({"steps":[{"action":"Write","confirm":true,
    "target":"n","args":{"value":"1"}}]})json";
  const auto send = [&](const std::string &id) {
    return dispatcher.handle_frame(9, fixture::make_request_json("program.run", id,
                                                                "inst-1", {{"program", confirmed}}));
  };
  {
    game_develop_autopilot::ExportState::Scope scope(state);
    ASSERT_TRUE(state.exporting());
    EXPECT_EQ(send("x1").error, gcp::ErrorCode::export_in_progress);
    EXPECT_EQ(sink.call_count(), 0u);
  }
  EXPECT_FALSE(state.exporting());
  const DispatchResult resumed = send("x2");
  EXPECT_EQ(resumed.error, gcp::ErrorCode::none);
  EXPECT_EQ(resumed.status, gcp::Status::ok);
  EXPECT_EQ(sink.call_count(), 1u);
}

TEST(GcpDispatcherTest, CapabilitiesGetServesInjectedActionCatalog) {
  using game_develop_autopilot::composition::actions::Catalog;
  using game_develop_autopilot::composition::actions::parse_catalog;
  const std::string catalog_text = R"json({
    "surface": "actions", "protocol_version": 1, "instance_id": "inst-1",
    "backend": "godot", "confirmation_default": "required",
    "sensitive_dimensions": ["resource"],
    "actions": [{"name": "Read", "description": "Read", "read_only": true,
      "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
      "dimensions": [{"name": "node_property", "description": "Node", "target_required": true,
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}}]}]
  })json";
  ControlService service;
  GcpDispatcher dispatcher(service, "inst-1");
  dispatcher.set_catalog_provider([catalog_text]() { return catalog_text; });
  bool ok = false;
  const DispatchResult result = dispatcher.handle_frame(
      9, fixture::make_request_json("capabilities.get", "c1", "inst-1"));
  EXPECT_EQ(result.error, gcp::ErrorCode::none);
  const gcp::GcpEnvelope response = fixture::parse_response(result.response_text, ok);
  ASSERT_TRUE(ok);
  EXPECT_EQ(response.status, gcp::Status::ok);
  const std::string *body = gcp::find_param(response.params, "result");
  ASSERT_NE(body, nullptr);
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(game_develop_autopilot::util::JsonValue::Parse(*body),
                            catalog, error)) << error;
  EXPECT_EQ(catalog.backend, "godot");
  EXPECT_EQ(catalog.instance_id, "inst-1");
  EXPECT_EQ(catalog.sensitive_dimensions.size(), 1u);
  ASSERT_EQ(catalog.actions.size(), 1u);
  EXPECT_EQ(catalog.actions[0].name, "Read");
  EXPECT_NE(body->find("capabilities"), std::string::npos);
  const DispatchResult wrong_backend = dispatcher.handle_frame(
      9, fixture::make_request_json("capabilities.get", "c2", "inst-1", {{"backend", "unity"}}));
  EXPECT_EQ(wrong_backend.error, gcp::ErrorCode::capability_mismatch);
  const DispatchResult wrong_surface = dispatcher.handle_frame(
      9, fixture::make_request_json("capabilities.get", "c3", "inst-1", {{"surface", "other"}}));
  EXPECT_EQ(wrong_surface.error, gcp::ErrorCode::result_unknown);
  const DispatchResult wrong_version = dispatcher.handle_frame(
      9, fixture::make_request_json("capabilities.get", "c4", "inst-1", {{"protocol_version", "2"}}));
  EXPECT_EQ(wrong_version.error, gcp::ErrorCode::unsupported_version);
}

TEST(GcpDispatcherTest, GodotCatalogEndToEndReadOnlyAndWrite) {
  using game_develop_autopilot::composition::actions::Binding;
  using game_develop_autopilot::composition::actions::Catalog;
  using game_develop_autopilot::composition::actions::backend_gate_code;
  using game_develop_autopilot::composition::actions::parse_catalog;
  using game_develop_autopilot::composition::godot_action_catalog;
  using JsonValue = game_develop_autopilot::util::JsonValue;
  const JsonValue doc = godot_action_catalog("godot-editor");
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parse_catalog(doc, catalog, error)) << error;
  ControlService service;
  RecordingSink sink;
  GcpDispatcher dispatcher(service, "inst-1", &sink);
  dispatcher.set_catalog_provider([doc]() { return doc.Dump(); });
  dispatcher.set_action_gate([&](const JsonValue &step, bool exporting,
                                 std::string &gate_error) {
    Binding binding;
    return backend_gate_code(catalog, catalog.backend, step, binding, gate_error,
                             exporting);
  });
  bool exporting = false;
  dispatcher.set_export_check([&]() { return exporting; });
  bool ok = false;
  const auto send = [&](const std::string &id, const std::string &method,
                        const gcp::Params &params) {
    return dispatcher.handle_frame(
        9, fixture::make_request_json(method, id, "inst-1", params));
  };
  const DispatchResult capabilities = send("e1", "capabilities.get", {});
  ASSERT_EQ(capabilities.error, gcp::ErrorCode::none);
  const gcp::GcpEnvelope caps = fixture::parse_response(capabilities.response_text, ok);
  ASSERT_TRUE(ok);
  const std::string *body = gcp::find_param(caps.params, "result");
  ASSERT_NE(body, nullptr);
  Catalog served;
  ASSERT_TRUE(parse_catalog(JsonValue::Parse(*body), served, error)) << error;
  EXPECT_EQ(served.backend, "godot");
  EXPECT_EQ(served.instance_id, "inst-1");
  const std::string read = R"json({"v":1,"backend":"godot","steps":[{"action":"NodeRead",
    "dimension":"node_property","target":"Root/Player","args":{"property":"position"}}]})json";
  EXPECT_EQ(send("e2", "program.run", {{"program", read}}).error,
            gcp::ErrorCode::none);
  EXPECT_EQ(sink.call_count(), 1u);
  const std::string write = R"json({"v":1,"backend":"godot","steps":[{"action":"NodeWrite",
    "dimension":"node_property","target":"Root/Player",
    "args":{"property":"position","value":"1"}}]})json";
  const DispatchResult rejected = send("e3", "program.run",
                                        {{"program", write}});
  EXPECT_EQ(rejected.error, gcp::ErrorCode::confirmation_required);
  EXPECT_EQ(rejected.status, gcp::Status::needs_confirmation);
  EXPECT_EQ(sink.call_count(), 1u);
  const std::string confirmed = R"json({"v":1,"backend":"godot","steps":[{"action":"NodeWrite",
    "dimension":"node_property","confirm":true,"target":"Root/Player",
    "args":{"property":"position","value":"1"}}]})json";
  EXPECT_EQ(send("e4", "program.run", {{"program", confirmed}}).error,
            gcp::ErrorCode::none);
  EXPECT_EQ(sink.call_count(), 2u);
  exporting = true;
  EXPECT_EQ(send("e5", "program.run", {{"program", confirmed}}).error,
            gcp::ErrorCode::export_in_progress);
  EXPECT_EQ(sink.call_count(), 2u);
  game_develop_autopilot::sanitize_policy::clear_sensitive_dimensions();
}
