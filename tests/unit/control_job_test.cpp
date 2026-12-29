#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>

#include "core/control/job_service.hpp"
#include "core/protocol/gcp_envelope.hpp"

namespace {

using namespace gda::control;
namespace gcp = gda::gcp;

TEST(ControlJobTest, CreateGetAndGenerationIsolation) {
  JobService service(1000);
  const TaskRecord record = service.create("inst-1", 1, "task-1", 100, 1000);
  EXPECT_EQ(record.state, gcp::TaskState::pending);
  EXPECT_EQ(record.ttl_ms, 100);
  EXPECT_EQ(record.created_at_ms, 1000);

  const TaskKey key{"inst-1", 1, "task-1"};
  ASSERT_TRUE(service.exists(key));
  const std::optional<TaskRecord> fetched = service.get(key);
  ASSERT_TRUE(fetched.has_value());
  EXPECT_EQ(fetched->key.task_id, "task-1");

  const TaskKey stale{"inst-1", 0, "task-1"};
  EXPECT_FALSE(service.exists(stale));
  EXPECT_FALSE(service.get(stale).has_value());
  const TaskKey wrong_instance{"inst-2", 1, "task-1"};
  EXPECT_FALSE(service.exists(wrong_instance));

  service.set_generation("inst-1", 2);
  EXPECT_EQ(service.generation("inst-1"), 2);
  EXPECT_EQ(service.generation("other"), 0);
  EXPECT_EQ(service.list("inst-1", 1).size(), 1u);
  EXPECT_TRUE(service.list("inst-1", 2).empty());
}

TEST(ControlJobTest, ProgressResultAndTerminalGuard) {
  JobService service;
  const std::string id = service.make_task_id();
  const TaskKey key{"inst-1", 1, id};
  service.create("inst-1", 1, id, 0, 0);
  EXPECT_TRUE(service.set_progress(key, 250, "working", 10));
  const std::optional<TaskRecord> progressed = service.get(key);
  ASSERT_TRUE(progressed.has_value());
  EXPECT_EQ(progressed->progress, 100);
  EXPECT_EQ(progressed->progress_message, "working");
  EXPECT_TRUE(service.advance(key, gcp::TaskState::running, 20));
  EXPECT_TRUE(service.set_result(key, "done", 30));
  const std::optional<TaskRecord> finished = service.get(key);
  ASSERT_TRUE(finished.has_value());
  EXPECT_EQ(finished->state, gcp::TaskState::succeeded);
  EXPECT_EQ(finished->result, "done");
  EXPECT_FALSE(service.set_progress(key, 5, "late", 40));
  EXPECT_FALSE(service.advance(key, gcp::TaskState::running, 40));
  EXPECT_FALSE(service.fail(key, gcp::ErrorCode::result_unknown, "late", 40));

  const std::string failed_id = service.make_task_id();
  const TaskKey failed_key{"inst-1", 1, failed_id};
  service.create("inst-1", 1, failed_id, 0, 0);
  EXPECT_TRUE(service.fail(failed_key, gcp::ErrorCode::result_unknown, "boom", 5));
  const std::optional<TaskRecord> failed = service.get(failed_key);
  ASSERT_TRUE(failed.has_value());
  EXPECT_EQ(failed->state, gcp::TaskState::failed);
  EXPECT_EQ(failed->error, gcp::ErrorCode::result_unknown);
}

TEST(ControlJobTest, CancellationStagesAdvanceMonotonically) {
  JobService service;
  const std::string id = service.make_task_id();
  const TaskKey key{"inst-1", 1, id};
  service.create("inst-1", 1, id, 0, 0);
  EXPECT_TRUE(service.advance(key, gcp::TaskState::running, 10));
  EXPECT_TRUE(service.request_cancel(key, 11));
  EXPECT_EQ(service.get(key)->state, gcp::TaskState::cancelling);
  EXPECT_EQ(service.get(key)->cancel_stage, gcp::CancelStage::requested);
  EXPECT_FALSE(service.advance_cancel(key, gcp::CancelStage::draining, 12));
  EXPECT_TRUE(
      service.advance_cancel(key, gcp::CancelStage::acknowledged, 12));
  EXPECT_TRUE(service.advance_cancel(key, gcp::CancelStage::draining, 13));
  EXPECT_TRUE(service.advance_cancel(key, gcp::CancelStage::completed, 14));
  EXPECT_EQ(service.get(key)->state, gcp::TaskState::cancelled);
  EXPECT_FALSE(service.request_cancel(key, 15));
}

TEST(ControlJobTest, TtlExpiryAndSnapshotRestore) {
  JobService source;
  const std::string id = source.make_task_id();
  const TaskKey key{"inst-1", 1, id};
  source.create("inst-1", 1, id, 100, 1000);
  EXPECT_TRUE(source.advance(key, gcp::TaskState::running, 1010));
  EXPECT_TRUE(source.set_progress(key, 40, "half", 1015));
  const std::string text = source.snapshot();
  EXPECT_FALSE(text.empty());

  JobService restored;
  ASSERT_TRUE(restored.restore(text));
  const std::optional<TaskRecord> recovered = restored.get(key);
  ASSERT_TRUE(recovered.has_value());
  EXPECT_EQ(recovered->state, gcp::TaskState::running);
  EXPECT_EQ(recovered->progress, 40);
  EXPECT_EQ(recovered->progress_message, "half");
  EXPECT_TRUE(restored.fail(key, gcp::ErrorCode::result_unknown, "boom", 1020));
  EXPECT_EQ(restored.expire(1119), 0u);
  EXPECT_EQ(restored.expire(1120), 1u);
  EXPECT_EQ(restored.size(), 0u);
  EXPECT_FALSE(restored.restore("broken\nline"));
}

TEST(ControlJobTest, RestoreCorruptSnapshotKeepsPreviousTasks) {
  JobService service;
  const std::string id = service.make_task_id();
  const TaskKey key{"inst-1", 1, id};
  service.create("inst-1", 1, id, 0, 0);

  EXPECT_FALSE(service.restore("junk"));
  EXPECT_EQ(service.size(), 1u);
  ASSERT_TRUE(service.get(key).has_value());
  EXPECT_FALSE(service.restore("inst\tx\ttask-1\t0\t0\tm\tr\t0\te\t0\t0\t0\t0"));
  EXPECT_EQ(service.size(), 1u);
  ASSERT_TRUE(service.get(key).has_value());
}

TEST(ControlJobTest, RebindingAndReleaseUpdateRequestLookup) {
  JobService service;
  const auto task = service.create("inst-1", 1, "task", 100, 1000, "program", 77);
  ASSERT_TRUE(service.bind_request(task.key, 88));
  EXPECT_FALSE(service.find_by_request(77).has_value());
  const auto rebound = service.find_by_request(88);
  ASSERT_TRUE(rebound.has_value());
  EXPECT_EQ(rebound->key.task_id, task.key.task_id);
  ASSERT_TRUE(service.advance(task.key, gcp::TaskState::running, 1001));
  ASSERT_TRUE(service.set_result(task.key, R"({"ok":true})", 1002));
  EXPECT_TRUE(service.erase(task.key));
  EXPECT_FALSE(service.find_by_request(88).has_value());
}

TEST(ControlJobTest, DeadlineExpiresRunningJob) {
  JobService service;
  const auto task = service.create("inst-1", 1, "task", 100, 1000, "program", 11, "", 5);
  ASSERT_TRUE(service.advance(task.key, gcp::TaskState::running, 1001));
  EXPECT_EQ(service.expire(1004), 0u);
  EXPECT_EQ(service.expire(1006), 1u);
  EXPECT_FALSE(service.get(task.key).has_value());
}

TEST(ControlJobTest, CancelByRequestRespectsTaskOwner) {
  JobService service;
  const TaskRecord record =
      service.create("inst-1", 3, "owned", 0, 0, "program", 42);
  EXPECT_EQ(record.kind, "program");
  EXPECT_EQ(record.request_id, 42);
  EXPECT_TRUE(service.bind_request(TaskKey{"inst-1", 3, "owned"}, 43));
  ASSERT_TRUE(service.find_by_request(43).has_value());
  EXPECT_TRUE(service.cancel_by_request(43, 10));
  EXPECT_FALSE(service.get(TaskKey{"inst-2", 3, "owned"}).has_value());
  EXPECT_FALSE(service.get(TaskKey{"inst-1", 2, "owned"}).has_value());

}

namespace {

template <typename T, typename = void> struct HasQueueMember : std::false_type {};
template <typename T>
struct HasQueueMember<T, std::void_t<decltype(T::queue)>> : std::true_type {};
static_assert(!HasQueueMember<TaskRecord>::value,
              "TaskRecord must not expose a raw CommandQueue pointer");

} // namespace

TEST(ControlJobTest, EraseRespectsInstanceAndGeneration) {
  JobService service;
  service.create("inst-1", 1, "task-1", 0, 0);
  EXPECT_FALSE(service.erase(TaskKey{"inst-2", 1, "task-1"}));
  EXPECT_FALSE(service.erase(TaskKey{"inst-1", 2, "task-1"}));
  EXPECT_TRUE(service.exists(TaskKey{"inst-1", 1, "task-1"}));
  EXPECT_TRUE(service.erase(TaskKey{"inst-1", 1, "task-1"}));
  EXPECT_FALSE(service.exists(TaskKey{"inst-1", 1, "task-1"}));
}

TEST(ControlJobTest, RestoreAcceptsAllKnownErrorCodes) {
  JobService service;
  const TaskKey key{"inst-1", 1, "task-digest"};
  service.create("inst-1", 1, "task-digest", 100, 1000);
  ASSERT_TRUE(service.fail(key, gcp::ErrorCode::digest_mismatch, "bad", 1001));
  const TaskKey busy_key{"inst-1", 1, "task-busy"};
  service.create("inst-1", 1, "task-busy", 100, 1000);
  ASSERT_TRUE(service.fail(busy_key, gcp::ErrorCode::project_busy, "busy", 1002));
  const std::string snapshot = service.snapshot();

  JobService restored;
  ASSERT_TRUE(restored.restore(snapshot));
  ASSERT_TRUE(restored.get(key).has_value());
  EXPECT_EQ(restored.get(key)->error, gcp::ErrorCode::digest_mismatch);
  ASSERT_TRUE(restored.get(busy_key).has_value());
  EXPECT_EQ(restored.get(busy_key)->error, gcp::ErrorCode::project_busy);
  EXPECT_FALSE(restored.restore(
      "inst-1\t1\tbad\t6\t0\tm\tr\t99\te\t0\t0\t0\t0\t\t0\t\t0\t0\t\t\t"));
}

TEST(ControlJobTest, SnapshotRestorePreservesTaskOwner) {
  JobService source;
  const TaskOwner owner{42, "run-42", "proj-42", "req-42"};
  const TaskRecord record =
      source.create("inst-1", 3, "owned", 0, 1000, "program", 7, "", 0, owner);
  const std::string snapshot = source.snapshot();

  JobService restored;
  ASSERT_TRUE(restored.restore(snapshot));
  const std::optional<TaskRecord> recovered = restored.get(record.key);
  ASSERT_TRUE(recovered.has_value());
  EXPECT_EQ(recovered->owner.connection_id, 42u);
  EXPECT_EQ(recovered->owner.client_run_id, "run-42");
  EXPECT_EQ(recovered->owner.client_project, "proj-42");
  EXPECT_EQ(recovered->owner.request_id, "req-42");
  EXPECT_FALSE(restored.is_owner(record.key, TaskOwner{}));
  EXPECT_TRUE(restored.is_owner(
      record.key, TaskOwner{43, "run-43", "proj-42", "req-43"}));
  EXPECT_FALSE(restored.is_owner(
      record.key, TaskOwner{42, "run-42", "proj-other", "req-42"}));
  EXPECT_TRUE(restored.is_owner(record.key, owner));
}

TEST(ControlJobTest, RestoreSyncsTaskCounterBeyondRestoredIds) {
  const std::string snapshot =
      "inst-1\t1\ttask-42\t3\t100\tmsg\tresult\t0\t\t0\t1000\t1000\t1000\n";
  JobService service;
  ASSERT_TRUE(service.restore(snapshot));
  const TaskRecord created = service.create("inst-1", 1);
  EXPECT_EQ(created.key.task_id, "task-43");
  EXPECT_TRUE(service.exists(TaskKey{"inst-1", 1, "task-42"}));
}

TEST(ControlJobTest, CapacityEvictionPrefersTerminalAndCancelsBoundExecution) {
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  JobService service;
  const TaskKey running_key{"inst-1", 1, "task-running"};
  service.create("inst-1", 1, "task-running", 0, 5000);
  auto execution = std::make_shared<game_develop_autopilot::CommandQueue::Execution>();
  ASSERT_TRUE(service.bind_execution(running_key, queue, execution));
  for (std::size_t i = 0; i < 4095; ++i) {
    const std::string id = "done-" + std::to_string(i);
    service.create("inst-1", 1, id, 0, 100);
    ASSERT_TRUE(service.set_result(TaskKey{"inst-1", 1, id}, "ok", 200));
  }
  service.create("inst-1", 1, "task-new");
  EXPECT_TRUE(service.exists(running_key));
  EXPECT_EQ(queue.stats().cancelled, 0u);
}

TEST(ControlJobTest, CapacityEvictionCancelsBoundExecutionWhenNoTerminalVictim) {
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  JobService service;
  const TaskKey bound_key{"inst-1", 1, "task-bound"};
  service.create("inst-1", 1, "task-bound", 0, 100);
  auto execution = std::make_shared<game_develop_autopilot::CommandQueue::Execution>();
  ASSERT_TRUE(service.bind_execution(bound_key, queue, execution));
  auto pending = queue.submit_tracked([] { return 0; }, execution.get());
  for (std::size_t i = 0; i < 4095; ++i) {
    service.create("inst-1", 1, "pending-" + std::to_string(i), 0, 200);
  }
  service.create("inst-1", 1, "task-latest", 0, 300);
  EXPECT_EQ(queue.stats().cancelled, 1u);
}

TEST(ControlJobTest, ExpireCancelsDeadlineExecutionAndAvoidsSignedOverflow) {
  game_develop_autopilot::CommandQueue queue;
  queue.drain();
  JobService service;
  const TaskRecord deadline_record =
      service.create("inst-1", 1, "", 0, 1000, "program", 1, "", 100);
  auto execution = std::make_shared<game_develop_autopilot::CommandQueue::Execution>();
  ASSERT_TRUE(service.bind_execution(deadline_record.key, queue, execution));
  auto pending = queue.submit_tracked([] { return 0; }, execution.get());
  EXPECT_EQ(service.expire(1200), 1u);
  EXPECT_EQ(queue.stats().cancelled, 1u);
  EXPECT_FALSE(service.exists(deadline_record.key));

  const TaskRecord overflow_record = service.create("inst-1", 2, "", 1000,
                                                   std::numeric_limits<std::int64_t>::max() - 10);
  ASSERT_TRUE(service.set_result(overflow_record.key, "ok",
                                 std::numeric_limits<std::int64_t>::max() - 10));
  EXPECT_EQ(service.expire(std::numeric_limits<std::int64_t>::max() - 10), 0u);
  EXPECT_TRUE(service.exists(overflow_record.key));
}

static_assert(std::is_same<decltype(&JobService::expire),
                           std::size_t (JobService::*)(std::int64_t) const>::value,
              "expire must be const");
static_assert(
    std::is_same<decltype(&JobService::request_cancel),
                 bool (JobService::*)(const TaskKey &, std::int64_t) const>::value,
    "request_cancel must be const");

TEST(ControlJobTest, ConstGetAndListExpireWithoutConstCast) {
  JobService mutable_service;
  const TaskRecord record =
      mutable_service.create("inst-1", 1, "task-const", 100, 1000);
  ASSERT_TRUE(mutable_service.set_result(record.key, "ok", 1010));
  const JobService &service = mutable_service;
  EXPECT_FALSE(service.get(record.key, 1111).has_value());
  EXPECT_TRUE(service.list("inst-1", 1, 1111).empty());
}

TEST(ControlJobTest, CreateSaturatesDeadlineOverflow) {
  const std::int64_t max = std::numeric_limits<std::int64_t>::max();
  JobService service;
  const TaskRecord record = service.create("inst-1", 1, "sat", 0, max - 10,
                                           "program", 1, "", max - 5);
  EXPECT_EQ(record.deadline_ms, max);
  const auto fetched = service.get(record.key);
  ASSERT_TRUE(fetched.has_value());
  EXPECT_EQ(fetched->deadline_ms, max);
  EXPECT_EQ(service.expire(max), 0u);
}

TEST(ControlJobTest, RestoreRejectsInconsistentStateAndNegativeFields) {
  const auto line = [](int state, int stage, std::int64_t request_id,
                       std::int64_t deadline_ms) {
    return "inst-1\t1\ttask-1\t" + std::to_string(state) +
           "\t0\tm\tr\t0\te\t" + std::to_string(stage) +
           "\t1000\t1000\t1000\tprogram\t" + std::to_string(request_id) +
           "\t\t" + std::to_string(deadline_ms) + "\t0\t\t\t";
  };
  JobService service;
  EXPECT_FALSE(service.restore(line(3, 3, 5, 0)));
  EXPECT_FALSE(service.restore(line(4, 0, 5, 0)));
  EXPECT_FALSE(service.restore(line(0, 2, 5, 0)));
  EXPECT_FALSE(service.restore(line(0, 0, -1, 0)));
  EXPECT_FALSE(service.restore(line(0, 0, 5, -5)));
  EXPECT_TRUE(service.restore(line(3, 1, 5, 0)));
  EXPECT_TRUE(service.restore(line(4, 3, 5, 10000)));
}

} // namespace
