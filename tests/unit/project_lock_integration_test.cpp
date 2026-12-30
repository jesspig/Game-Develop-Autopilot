#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "core/command_queue.hpp"
#include "core/control/control_service.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "core/control/gcp_invocation_sink.hpp"
#include "core/control/invocation_service.hpp"
#include "core/control/job_service.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "core/transport/ipc_waiters.hpp"
#include "support/gcp_dispatcher_fixture.hpp"
#include "util/json_value.hpp"

namespace {

using gda::gcp::ErrorCode;
using gda::gcp::Params;
using gda::gcp::Status;
using gda::gcp::TaskState;
using gda::control::ControlService;
using gda::control::FixedClock;
using gda::control::GcpDispatcher;
using gda::control::InvocationRequest;
using gda::control::InvocationResult;
using gda::control::InvocationSink;
using gda::control::TaskKey;
using gda::control::TaskOwner;
using gda::control::TaskRecord;
using game_develop_autopilot::util::JsonValue;
using game_develop_autopilot::GcpInvocationSink;

constexpr const char *kProject = "C:/projects/lock-integration";

std::string request_json(const std::string &method, const std::string &id,
                         const Params &params, const std::string &run_id,
                         std::int64_t deadline_ms = 5000,
                         const std::string &client_project = "C:/cli") {
  gda::gcp::GcpEnvelope envelope;
  envelope.v = gda::gcp::kEnvelopeVersion;
  envelope.kind = gda::gcp::Kind::request;
  envelope.id = id;
  envelope.instance_id = "inst-1";
  envelope.method = method;
  envelope.params = params;
  envelope.trace.traceparent = gda::control::fixture::make_traceparent(7);
  envelope.client_run_id = run_id;
  envelope.client_project = client_project;
  envelope.deadline_ms = deadline_ms;
  std::string text;
  GcpDispatcher::encode(envelope, text);
  return text;
}

Params run_param() { return Params{{"program", R"({"steps":[]})"}}; }

void use_project(ControlService &service, FixedClock &clock,
                 const std::string &project) {
  service.invocation().set_clock(&clock);
  service.invocation().set_project_root_provider(
      [project]() { return project; });
}

class ControllableSink : public InvocationSink {
 public:
  enum class Mode { kSyncOk, kSyncError, kPending };
  explicit ControllableSink(
      gda::control::JobService &jobs,
      game_develop_autopilot::CommandQueue *queue = nullptr)
      : jobs_(jobs),
        queue_(queue),
        execution_(
            std::make_shared<game_develop_autopilot::CommandQueue::Execution>()) {}

  InvocationResult dispatch(const InvocationRequest &request) override {
    ++calls;
    last = request;
    InvocationResult result;
    if (mode == Mode::kSyncError) {
      result.status = Status::error;
      result.error = ErrorCode::result_unknown;
      result.error_message = "sink failed";
      return result;
    }
    if (mode == Mode::kPending) {
      const std::string task_id = jobs_.make_task_id();
      jobs_.create(request.instance_id, request.generation, task_id, 0,
                   gda::control::SystemClock().now_ms(),
                   TaskOwner{request.connection_id, request.client_run_id,
                             request.client_project, request.request_id});
      if (queue_ != nullptr) {
        const TaskKey key{request.instance_id, request.generation, task_id};
        jobs_.bind_execution(key, *queue_, execution_);
      }
      result.status = Status::pending;
      result.task_id = task_id;
      result.payload = "pending";
      return result;
    }
    result.status = Status::ok;
    result.payload = "done";
    return result;
  }

  Mode mode = Mode::kSyncOk;
  int calls = 0;
  InvocationRequest last;

 private:
  gda::control::JobService &jobs_;
  game_develop_autopilot::CommandQueue *queue_ = nullptr;
  std::shared_ptr<game_develop_autopilot::CommandQueue::Execution> execution_;
};

TEST(ProjectLockIntegrationTest, SequentialRequestsOnSameProjectBothComplete) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  ControllableSink sink(service.jobs());
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto first = dispatcher.handle_frame(
      1, request_json("program.run", "seq-1", run_param(), "run-1"));
  EXPECT_EQ(first.status, Status::ok);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
  const auto second = dispatcher.handle_frame(
      1, request_json("program.run", "seq-2", run_param(), "run-1"));
  EXPECT_EQ(second.status, Status::ok);
  EXPECT_EQ(sink.calls, 2);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
}

TEST(ProjectLockIntegrationTest, BusyRequestIsRetryableAndLeavesNoWaiter) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  ControllableSink sink(service.jobs());
  sink.mode = ControllableSink::Mode::kPending;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto first = dispatcher.handle_frame(
      1, request_json("program.run", "busy-holder", run_param(), "run-1"));
  ASSERT_EQ(first.status, Status::pending);
  ASSERT_TRUE(service.invocation().project_lock().is_held(kProject));
  const auto holder = service.invocation().project_lock().holder(kProject);
  EXPECT_EQ(holder.request_id, "busy-holder");
  EXPECT_EQ(holder.task_id, first.task_id);
  EXPECT_EQ(holder.acquired_at_ms, 1000);

  const auto busy = dispatcher.handle_frame(
      2, request_json("program.run", "busy-second", run_param(), "run-2"));
  EXPECT_EQ(busy.state, gda::control::DispatchState::terminal);
  EXPECT_EQ(busy.status, Status::error);
  EXPECT_EQ(busy.error, ErrorCode::project_busy);
  EXPECT_EQ(gda::gcp::error_numeric(busy.error), 20);
  EXPECT_NE(busy.error_message.find("busy-holder"), std::string::npos);
  EXPECT_EQ(service.invocation().project_lock().size(), 1u);
  EXPECT_EQ(sink.calls, 1);

  const TaskKey key{"inst-1", 0, first.task_id};
  ASSERT_TRUE(service.jobs().set_result(key, "done",
                                        gda::control::SystemClock().now_ms()));
  EXPECT_TRUE(service.invocation().release_task(first.task_id));
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
  EXPECT_FALSE(service.invocation().release_task(first.task_id));
}

TEST(ProjectLockIntegrationTest, DifferentProjectsRunInParallel) {
  ControlService first_service;
  FixedClock first_clock(1000);
  use_project(first_service, first_clock, "C:/projects/A");
  ControllableSink first_sink(first_service.jobs());
  first_sink.mode = ControllableSink::Mode::kPending;
  GcpDispatcher first_dispatcher(first_service, "inst-1", &first_sink);

  ControlService second_service;
  FixedClock second_clock(1000);
  use_project(second_service, second_clock, "C:/projects/B");
  ControllableSink second_sink(second_service.jobs());
  GcpDispatcher second_dispatcher(second_service, "inst-1", &second_sink);

  const auto first = first_dispatcher.handle_frame(
      1, request_json("program.run", "parallel-a", run_param(), "run-a"));
  EXPECT_EQ(first.status, Status::pending);
  const auto second = second_dispatcher.handle_frame(
      1, request_json("program.run", "parallel-b", run_param(), "run-b"));
  EXPECT_EQ(second.status, Status::ok);
  EXPECT_TRUE(first_service.invocation().project_lock().is_held("C:/projects/A"));
  EXPECT_FALSE(second_service.invocation().project_lock().is_held("C:/projects/B"));
}

TEST(ProjectLockIntegrationTest, OnlyProjectCanCancelAndCancelReleasesLock) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  ControllableSink sink(service.jobs(), &queue);
  sink.mode = ControllableSink::Mode::kPending;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto started = dispatcher.handle_frame(
      1, request_json("program.run", "owned", run_param(), "run-owner"));
  ASSERT_EQ(started.status, Status::pending);
  const TaskKey key{"inst-1", 0, started.task_id};

  const Params cancel_param{{"task_id", started.task_id}};
  const auto stranger = dispatcher.handle_frame(
      2, request_json("task.cancel", "cancel-stranger", cancel_param, "run-other", 5000, "C:/other"));
  EXPECT_EQ(stranger.error, ErrorCode::task_not_found);
  EXPECT_TRUE(service.invocation().project_lock().is_held(kProject));

  const auto owner = dispatcher.handle_frame(
      3, request_json("task.cancel", "cancel-owner", cancel_param, "run-owner"));
  EXPECT_EQ(owner.status, Status::ok);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
  EXPECT_EQ(service.jobs().get(key)->state, TaskState::cancelled);
}

TEST(ProjectLockIntegrationTest, TaskGetAndListAreProjectScoped) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  ControllableSink sink(service.jobs());
  sink.mode = ControllableSink::Mode::kPending;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto owned = dispatcher.handle_frame(
      1, request_json("program.run", "visible", run_param(), "run-owner"));
  ASSERT_EQ(owned.status, Status::pending);
  const std::string foreign_id = service.jobs().make_task_id();
  service.jobs().create("inst-1", 0, foreign_id, 0,
                        gda::control::SystemClock().now_ms(),
                        TaskOwner{2, "run-other", "C:/other", "foreign"});

  const Params get_owned{{"task_id", owned.task_id}};
  const auto hidden = dispatcher.handle_frame(
      2, request_json("task.get", "get-stranger", get_owned, "run-other", 5000, "C:/other"));
  EXPECT_EQ(hidden.error, ErrorCode::task_not_found);
  const auto visible = dispatcher.handle_frame(
      3, request_json("task.get", "get-owner", get_owned, "run-owner"));
  EXPECT_EQ(visible.status, Status::ok);
  EXPECT_NE(visible.response_text.find(owned.task_id), std::string::npos);

  const auto list_same = dispatcher.handle_frame(
      4, request_json("task.list", "list-same-project", Params(), "run-other"));
  EXPECT_EQ(list_same.status, Status::ok);
  EXPECT_NE(list_same.response_text.find(owned.task_id), std::string::npos);
  EXPECT_EQ(list_same.response_text.find(foreign_id), std::string::npos);

  const auto list_other = dispatcher.handle_frame(
      5, request_json("task.list", "list-stranger", Params(), "run-other", 5000, "C:/other"));
  EXPECT_EQ(list_other.status, Status::ok);
  EXPECT_EQ(list_other.response_text.find(owned.task_id), std::string::npos);
  EXPECT_NE(list_other.response_text.find(foreign_id), std::string::npos);

  const std::vector<TaskRecord> all = service.jobs().list("inst-1", 0, 0, nullptr);
  EXPECT_EQ(all.size(), 2u);
}

TEST(ProjectLockIntegrationTest, TaskQueryFollowsProjectScopeAcrossConnections) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  ControllableSink sink(service.jobs());
  sink.mode = ControllableSink::Mode::kPending;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto started = dispatcher.handle_frame(
      1, request_json("program.run", "project-scope-start", run_param(), "run-1"));
  ASSERT_EQ(started.status, Status::pending);

  const Params get{{"task_id", started.task_id}};
  const auto queried = dispatcher.handle_frame(
      2, request_json("task.get", "get-other-conn", get, "run-2"));
  EXPECT_EQ(queried.status, Status::ok);
  EXPECT_NE(queried.response_text.find(started.task_id), std::string::npos);

  const auto listed = dispatcher.handle_frame(
      3, request_json("task.list", "list-other-conn", Params(), "run-3"));
  EXPECT_EQ(listed.status, Status::ok);
  EXPECT_NE(listed.response_text.find(started.task_id), std::string::npos);

  const auto foreign = dispatcher.handle_frame(
      4, request_json("task.get", "get-foreign", get, "run-4", 5000, "C:/other"));
  EXPECT_EQ(foreign.error, ErrorCode::task_not_found);
}

TEST(ProjectLockIntegrationTest, DisconnectDoesNotReleaseRunningTask) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  ControllableSink sink(service.jobs());
  sink.mode = ControllableSink::Mode::kPending;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto started = dispatcher.handle_frame(
      1, request_json("program.run", "disconnect", run_param(), "run-1"));
  ASSERT_EQ(started.status, Status::pending);
  dispatcher.close_connection(1);
  EXPECT_TRUE(service.invocation().project_lock().is_held(kProject));

  const TaskKey key{"inst-1", 0, started.task_id};
  ASSERT_TRUE(service.jobs().set_result(key, "done",
                                        gda::control::SystemClock().now_ms()));
  EXPECT_TRUE(service.invocation().release_task(started.task_id));
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
}

TEST(ProjectLockIntegrationTest, SynchronousFailureReleasesLock) {
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  ControllableSink sink(service.jobs());
  sink.mode = ControllableSink::Mode::kSyncError;
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto failed = dispatcher.handle_frame(
      1, request_json("program.run", "sync-fail", run_param(), "run-1"));
  EXPECT_EQ(failed.status, Status::error);
  EXPECT_EQ(failed.error, ErrorCode::result_unknown);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
}

TEST(ProjectLockIntegrationTest, WorkerTerminalReleasesLockWithoutTaskGet) {
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  game_develop_autopilot::IpcWaiterSet workers;
  workers.open();
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  std::atomic<int> releases{0};
  auto execute = [](const JsonValue &) {
    return JsonValue::Parse(R"({"ok":true,"value":42})");
  };
  GcpInvocationSink sink(
      execute, &workers, &queue, &service.jobs(), [] {}, "inst-1",
      [&](const std::string &task_id) {
        ++releases;
        service.invocation().release_task(task_id);
      });
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto started = dispatcher.handle_frame(
      1, request_json("program.run", "worker-ok", run_param(), "run-worker"));
  ASSERT_EQ(started.status, Status::pending);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (queue.stats().pending == 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  queue.drain();
  workers.join();
  queue.close();

  EXPECT_EQ(releases.load(), 1);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
  const TaskKey key{"inst-1", 0, started.task_id};
  ASSERT_TRUE(service.jobs().get(key).has_value());
  EXPECT_EQ(service.jobs().get(key)->state, TaskState::succeeded);
}

TEST(ProjectLockIntegrationTest, WorkerExceptionReleasesLockAtTerminal) {
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  game_develop_autopilot::IpcWaiterSet workers;
  workers.open();
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  std::atomic<int> releases{0};
  auto execute = [](const JsonValue &) -> JsonValue {
    throw std::runtime_error("boom");
  };
  GcpInvocationSink sink(
      execute, &workers, &queue, &service.jobs(), [] {}, "inst-1",
      [&](const std::string &task_id) {
        ++releases;
        service.invocation().release_task(task_id);
      });
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto started = dispatcher.handle_frame(
      1, request_json("program.run", "worker-throw", run_param(), "run-worker"));
  ASSERT_EQ(started.status, Status::pending);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (queue.stats().pending == 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  queue.drain();
  workers.join();
  queue.close();

  EXPECT_EQ(releases.load(), 1);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
  const TaskKey key{"inst-1", 0, started.task_id};
  ASSERT_TRUE(service.jobs().get(key).has_value());
  EXPECT_EQ(service.jobs().get(key)->state, TaskState::failed);
}

TEST(ProjectLockIntegrationTest, WorkerDeadlineReleasesLockAtTerminal) {
  constexpr std::int64_t kDeadlineMs = 5;
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  game_develop_autopilot::IpcWaiterSet workers;
  workers.open();
  ControlService service;
  FixedClock clock(1000);
  use_project(service, clock, kProject);
  std::atomic<int> releases{0};
  auto execute = [](const JsonValue &) {
    return JsonValue::Parse(R"({"ok":true})");
  };
  GcpInvocationSink sink(
      execute, &workers, &queue, &service.jobs(), [] {}, "inst-1",
      [&](const std::string &task_id) {
        ++releases;
        service.invocation().release_task(task_id);
      });
  GcpDispatcher dispatcher(service, "inst-1", &sink);

  const auto started = dispatcher.handle_frame(
      1, request_json("program.run", "worker-timeout", run_param(), "run-worker",
                      kDeadlineMs));
  ASSERT_EQ(started.status, Status::pending);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (queue.stats().pending == 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(2 * kDeadlineMs));
  queue.drain();
  workers.join();
  queue.close();

  EXPECT_EQ(releases.load(), 1);
  EXPECT_FALSE(service.invocation().project_lock().is_held(kProject));
  const TaskKey key{"inst-1", 0, started.task_id};
  ASSERT_TRUE(service.jobs().get(key).has_value());
  EXPECT_EQ(service.jobs().get(key)->state, TaskState::failed);
  EXPECT_EQ(service.jobs().get(key)->error, ErrorCode::main_thread_timeout);
}

} // namespace
