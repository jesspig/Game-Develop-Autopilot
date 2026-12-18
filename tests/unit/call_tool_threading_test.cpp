#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "core/control/gcp_invocation_sink.hpp"

TEST(CompositionDispatchTest, ExportStartingAfterSubmissionBlocksExecution) {
  using namespace game_develop_autopilot;
  CommandQueue queue;
  queue.drain();
  gda::control::JobService jobs;
  int calls = 0;
  IpcWaiterSet workers;
  workers.open();
  GcpInvocationSink sink([&](const util::JsonValue &) {
    ++calls;
    return util::JsonValue::Parse(R"({"ok":true,"value":null})");
  }, &workers, &queue, &jobs, {}, "instance");
  gda::control::InvocationRequest request;
  request.instance_id = "instance";
  request.request_id = "before-export";
  request.program = R"({"steps":[{"backend":"godot","verb":"tree","ref":{"dimension":"scene","value":"."}}]})";
  const auto started = sink.dispatch(request);
  EXPECT_EQ(started.status, gda::gcp::Status::pending);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (!queue.stats().pending && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  EXPECT_EQ(queue.stats().pending, 1u);
  ExportState state;
  {
    ExportState::Scope scope(state);
    queue.drain();
  }
  queue.close();
  workers.join();
  EXPECT_EQ(calls, 0);
  const auto record = jobs.get({request.instance_id, request.generation, started.task_id});
  ASSERT_TRUE(record);
  EXPECT_EQ(record->state, gda::gcp::TaskState::failed);
  EXPECT_NE(record->error_message.find("export"), std::string::npos);
}

TEST(CompositionDispatchTest, ExpiredPlanCannotRunOnLaterDrain) {
  using namespace game_develop_autopilot;
  CommandQueue queue;
  gda::control::JobService jobs;
  IpcWaiterSet workers;
  workers.open();
  int calls = 0;
  GcpInvocationSink sink([&](const util::JsonValue &) {
    ++calls;
    return util::JsonValue::Parse(R"({"ok":true,"value":null})");
  }, &workers, &queue, &jobs, {}, "instance");
  gda::control::InvocationRequest request;
  request.instance_id = "instance";
  request.request_id = "expired";
  request.deadline_ms = 1;
  request.program = R"({"steps":[{"verb":"delete","confirm":true}]})";
  const auto started = sink.dispatch(request);
  EXPECT_EQ(started.status, gda::gcp::Status::pending);
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  const gda::control::TaskKey key{request.instance_id, request.generation, started.task_id};
  while (std::chrono::steady_clock::now() < until) {
    queue.drain();
    const auto record = jobs.get(key);
    if (record && gda::gcp::is_terminal_task(record->state)) break;
    std::this_thread::yield();
  }
  queue.close();
  workers.join();
  EXPECT_EQ(calls, 0);
  const auto record = jobs.get(key);
  ASSERT_TRUE(record);
  EXPECT_EQ(record->error, gda::gcp::ErrorCode::main_thread_timeout);
}
