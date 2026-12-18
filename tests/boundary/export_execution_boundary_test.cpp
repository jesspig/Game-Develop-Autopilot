#include "core/control/gcp_invocation_sink.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace {

using namespace game_develop_autopilot;

TEST(ExportExecutionBoundaryTest, ExportStartingAfterSubmissionBlocksQueuedProgram) {
  CommandQueue queue;
  gda::control::JobService jobs;
  std::atomic<int> calls{0}, releases{0};
  IpcWaiterSet workers;
  workers.open();
  GcpInvocationSink sink([&](const util::JsonValue &) {
    ++calls;
    return util::JsonValue::Parse(R"({"ok":true,"value":null})");
  }, &workers, &queue, &jobs, [&] { ++releases; }, "editor");
  gda::control::InvocationRequest request;
  request.instance_id = "editor";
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
    ExportState::Scope exporting(state);
    queue.drain();
  }
  queue.close();
  workers.join();
  EXPECT_EQ(calls.load(), 0);
  EXPECT_EQ(releases.load(), 1);
  const auto record = jobs.get({request.instance_id, request.generation, started.task_id});
  ASSERT_TRUE(record);
  EXPECT_EQ(record->state, gda::gcp::TaskState::failed);
  const auto error = util::JsonValue::Parse(record->error_message);
  EXPECT_FALSE(error.At("ok").GetBool());
  EXPECT_EQ(error.At("error").GetString(), "export in progress");
}

TEST(ExportExecutionBoundaryTest, DuplicateConfirmationNeverCreatesWork) {
  CommandQueue queue;
  gda::control::JobService jobs;
  IpcWaiterSet workers;
  GcpInvocationSink sink([](const util::JsonValue &) { return util::JsonValue(); },
                         &workers, &queue, &jobs, {}, "editor");
  gda::control::InvocationRequest request;
  request.instance_id = "editor";
  request.program = R"({"steps":[{"verb":"delete","confirm":false,"confirm":true}]})";
  const auto rejected = sink.dispatch(request);
  EXPECT_EQ(rejected.status, gda::gcp::Status::error);
  EXPECT_TRUE(rejected.task_id.empty());
  EXPECT_EQ(jobs.size(), 0u);
  EXPECT_EQ(queue.stats().submitted, 0u);
}

}
