#include "core/control/project_operation_lock.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using gda::control::ProjectLockOwner;
using gda::control::ProjectLockStatus;
using gda::control::ProjectOperationLock;

namespace {

ProjectLockOwner owner(const std::string &request_id, const std::string &task_id,
                       std::uint64_t connection_id = 1) {
  ProjectLockOwner result;
  result.request_id = request_id;
  result.task_id = task_id;
  result.connection_id = connection_id;
  result.client_run_id = "run-1";
  result.client_project = "C:/owner";
  result.pid = 4242;
  return result;
}

} // namespace

TEST(ProjectOperationLockTest, SameProjectQueuesSecondRequest) {
  ProjectOperationLock lock;
  const auto first = lock.acquire("C:/projects/A", owner("r1", "t1"), 100, 5000);
  EXPECT_EQ(first.status, ProjectLockStatus::kAcquired);
  EXPECT_EQ(first.holder.task_id, "t1");
  const auto second = lock.acquire("C:/projects/A/", owner("r2", "t2", 2), 110, 5000);
  EXPECT_EQ(second.status, ProjectLockStatus::kQueued);
  EXPECT_EQ(second.holder.task_id, "t1");
  EXPECT_EQ(lock.waiters("C:/projects/A").size(), 1u);
  EXPECT_TRUE(lock.is_held("C:/projects/A"));
}

TEST(ProjectOperationLockTest, DifferentProjectsRunInParallel) {
  ProjectOperationLock lock;
  EXPECT_EQ(lock.acquire("C:/projects/A", owner("r1", "t1"), 100, 5000).status,
            ProjectLockStatus::kAcquired);
  EXPECT_EQ(lock.acquire("C:/projects/B", owner("r2", "t2", 2), 100, 5000).status,
            ProjectLockStatus::kAcquired);
  EXPECT_EQ(lock.size(), 2u);
}

TEST(ProjectOperationLockTest, ReleasePromotesOldestWaiter) {
  ProjectOperationLock lock;
  lock.acquire("C:/projects/A", owner("r1", "t1"), 100, 5000);
  lock.acquire("C:/projects/A", owner("r2", "t2", 2), 110, 5000);
  lock.acquire("C:/projects/A", owner("r3", "t3", 3), 120, 5000);
  ASSERT_TRUE(lock.release("C:/projects/A", "t1"));
  EXPECT_EQ(lock.holder("C:/projects/A").task_id, "t2");
  EXPECT_EQ(lock.waiters("C:/projects/A").size(), 1u);
  const auto promoted = lock.poll(200);
  EXPECT_TRUE(promoted.empty());
  ASSERT_TRUE(lock.release("C:/projects/A", "t2"));
  EXPECT_EQ(lock.holder("C:/projects/A").task_id, "t3");
  EXPECT_FALSE(lock.release("C:/projects/A", "t1"));
  EXPECT_TRUE(lock.release("C:/projects/A", "t3"));
  EXPECT_FALSE(lock.is_held("C:/projects/A"));
}

TEST(ProjectOperationLockTest, PollDropsExpiredWaiter) {
  ProjectOperationLock lock;
  lock.acquire("C:/projects/A", owner("r1", "t1"), 100, 5000);
  lock.acquire("C:/projects/A", owner("r2", "t2", 2), 110, 200);
  const auto promoted = lock.poll(300);
  EXPECT_TRUE(promoted.empty());
  EXPECT_TRUE(lock.waiters("C:/projects/A").empty());
}

TEST(ProjectOperationLockTest, CancelAndDisconnectRemoveWaiters) {
  ProjectOperationLock lock;
  lock.acquire("C:/projects/A", owner("r1", "t1"), 100, 5000);
  lock.acquire("C:/projects/A", owner("r2", "t2", 2), 110, 5000);
  lock.acquire("C:/projects/A", owner("r3", "t3", 3), 120, 5000);
  EXPECT_TRUE(lock.cancel_waiter("C:/projects/A", "t2"));
  EXPECT_EQ(lock.close_connection(3), 1u);
  EXPECT_TRUE(lock.waiters("C:/projects/A").empty());
  EXPECT_EQ(lock.holder("C:/projects/A").task_id, "t1");
}

TEST(ProjectOperationLockTest, StaleRequestIsRejectedAndOwnerIsObservable) {
  ProjectOperationLock lock;
  lock.acquire("C:/projects/A", owner("r1", "t1", 9), 100, 5000);
  const auto late = lock.acquire("C:/projects/A", owner("r2", "t2", 2), 6000, 5000);
  EXPECT_EQ(late.status, ProjectLockStatus::kStale);
  const auto holder = lock.holder("C:/projects/A");
  EXPECT_EQ(holder.request_id, "r1");
  EXPECT_EQ(holder.client_run_id, "run-1");
  EXPECT_NE(holder.describe().find("pid=4242"), std::string::npos);
  EXPECT_TRUE(lock.release("C:/projects/A", "t1"));
}