#include "core/control/project_operation_lock.hpp"

#include <gtest/gtest.h>

#include <string>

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

TEST(ProjectOperationLockTest, SameProjectSecondRequestIsBusyWithHolder) {
  ProjectOperationLock lock;
  const auto first = lock.acquire("C:/projects/A", owner("r1", ""), 100);
  EXPECT_EQ(first.status, ProjectLockStatus::kAcquired);
  EXPECT_EQ(first.holder.acquired_at_ms, 100);
  ProjectLockOwner second_owner = owner("r2", "");
  second_owner.task_id.clear();
  const auto second = lock.acquire("C:/projects/A/", second_owner, 110);
  EXPECT_EQ(second.status, ProjectLockStatus::kBusy);
  EXPECT_EQ(second.holder.request_id, "r1");
  EXPECT_NE(second.message.find("r1"), std::string::npos);
  EXPECT_TRUE(lock.is_held("C:/projects/A"));
  EXPECT_EQ(lock.size(), 1u);
}

TEST(ProjectOperationLockTest, DifferentProjectsRunInParallel) {
  ProjectOperationLock lock;
  EXPECT_EQ(lock.acquire("C:/projects/A", owner("r1", ""), 100).status,
            ProjectLockStatus::kAcquired);
  EXPECT_EQ(lock.acquire("C:/projects/B", owner("r2", ""), 100).status,
            ProjectLockStatus::kAcquired);
  EXPECT_EQ(lock.size(), 2u);
}

TEST(ProjectOperationLockTest, ReleaseByRequestIdIsIdempotent) {
  ProjectOperationLock lock;
  ASSERT_EQ(lock.acquire("C:/projects/A", owner("r1", ""), 100).status,
            ProjectLockStatus::kAcquired);
  EXPECT_TRUE(lock.release("C:/projects/A/", "r1"));
  EXPECT_FALSE(lock.release("C:/projects/A", "r1"));
  EXPECT_FALSE(lock.is_held("C:/projects/A"));
  EXPECT_EQ(lock.size(), 0u);
}

TEST(ProjectOperationLockTest, DifferentRequestCannotBypassBusyWithHolderTaskId) {
  ProjectOperationLock lock;
  ASSERT_EQ(lock.acquire("C:/projects/A", owner("r1", "t1"), 100).status,
            ProjectLockStatus::kAcquired);
  ProjectLockOwner same_task = owner("r2", "t1", 2);
  EXPECT_EQ(lock.acquire("C:/projects/A", same_task, 110).status,
            ProjectLockStatus::kBusy);
  ProjectLockOwner no_request = owner("", "t1", 3);
  EXPECT_EQ(lock.acquire("C:/projects/A", no_request, 120).status,
            ProjectLockStatus::kBusy);
}

TEST(ProjectOperationLockTest, DescribeEscapesInjectedFields) {
  ProjectOperationLock lock;
  ProjectLockOwner malicious = owner("r1", "");
  malicious.client_project = "C:/owner pid=9999\nforged=1";
  malicious.client_run_id = "run x=1";
  ASSERT_EQ(lock.acquire("C:/projects/A", malicious, 100).status,
            ProjectLockStatus::kAcquired);
  const std::string text = lock.holder("C:/projects/A").describe();
  EXPECT_EQ(text.find('\n'), std::string::npos);
  EXPECT_EQ(text.find("\r"), std::string::npos);
  EXPECT_EQ(text.find("pid=9999"), std::string::npos);
  EXPECT_EQ(text.find("forged=1"), std::string::npos);
  EXPECT_NE(text.find("request_id=r1"), std::string::npos);
  EXPECT_NE(text.find("pid=4242"), std::string::npos);
  const auto busy = lock.acquire("C:/projects/A", owner("r2", ""), 110);
  EXPECT_EQ(busy.message.find('\n'), std::string::npos);
  EXPECT_EQ(busy.message.find("pid=9999"), std::string::npos);
}

TEST(ProjectOperationLockTest, BindTaskAllowsReleaseByTaskId) {
  ProjectOperationLock lock;
  ASSERT_EQ(lock.acquire("C:/projects/A", owner("r1", ""), 100).status,
            ProjectLockStatus::kAcquired);
  EXPECT_TRUE(lock.bind_task("C:/projects/A/", "r1", "t1"));
  const ProjectLockOwner held = lock.holder("C:/projects/A");
  EXPECT_EQ(held.request_id, "r1");
  EXPECT_EQ(held.task_id, "t1");
  EXPECT_EQ(held.acquired_at_ms, 100);
  EXPECT_TRUE(lock.release("C:/projects/A", "t1"));
  EXPECT_FALSE(lock.is_held("C:/projects/A"));
}

TEST(ProjectOperationLockTest, SameOwnerRetryIsIdempotent) {
  ProjectOperationLock lock;
  ASSERT_EQ(lock.acquire("C:/projects/A", owner("r1", ""), 100).status,
            ProjectLockStatus::kAcquired);
  const auto retry = lock.acquire("C:/projects/A", owner("r1", ""), 200);
  EXPECT_EQ(retry.status, ProjectLockStatus::kAcquired);
  EXPECT_EQ(retry.holder.acquired_at_ms, 100);
  EXPECT_EQ(lock.size(), 1u);
}

TEST(ProjectOperationLockTest, EmptyPathIsRejected) {
  ProjectOperationLock lock;
  const auto result = lock.acquire("", owner("r1", ""), 100);
  EXPECT_EQ(result.status, ProjectLockStatus::kBusy);
  EXPECT_NE(result.message.find("empty"), std::string::npos);
  EXPECT_FALSE(lock.is_held(""));
}

TEST(ProjectOperationLockTest, HolderDescriptionIncludesObservabilityFields) {
  ProjectOperationLock lock;
  ASSERT_EQ(lock.acquire("C:/projects/A", owner("r1", ""), 12345).status,
            ProjectLockStatus::kAcquired);
  const std::string text = lock.holder("C:/projects/A").describe();
  EXPECT_NE(text.find("request_id=r1"), std::string::npos);
  EXPECT_NE(text.find("connection_id=1"), std::string::npos);
  EXPECT_NE(text.find("pid=4242"), std::string::npos);
  EXPECT_NE(text.find("acquired_at_ms=12345"), std::string::npos);
}

#ifdef _WIN32
TEST(ProjectOperationLockTest, WindowsPathsIgnoreCaseAndSeparatorStyle) {
  ProjectOperationLock lock;
  ASSERT_EQ(lock.acquire(R"(C:\Projects\A\)", owner("r1", ""), 100).status,
            ProjectLockStatus::kAcquired);
  const auto busy = lock.acquire("c:/projects/a", owner("r2", ""), 110);
  EXPECT_EQ(busy.status, ProjectLockStatus::kBusy);
  EXPECT_TRUE(lock.release("C:/PROJECTS/A", "r1"));
}
#endif

TEST(ProjectOperationLockTest, ClearReleasesAllProjects) {
  ProjectOperationLock lock;
  lock.acquire("C:/projects/A", owner("r1", ""), 100);
  lock.acquire("C:/projects/B", owner("r2", ""), 100);
  lock.clear();
  EXPECT_EQ(lock.size(), 0u);
  EXPECT_FALSE(lock.is_held("C:/projects/A"));
}
