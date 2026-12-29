#include "core/command_queue.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>

using game_develop_autopilot::CommandQueue;

TEST(CommandQueueTest, WaitingBatchStaysCancellableAndCountsAgainstCapacity) {
  CommandQueue queue(2);
  std::promise<void> entered, release;
  auto first = queue.submit_tracked([&] {
    entered.set_value();
    release.get_future().wait();
  });
  int calls = 0;
  auto second = queue.submit_tracked([&] { ++calls; });
  std::thread worker([&] {
    entered.get_future().wait();
    EXPECT_FALSE(queue.cancel(first.id));
    EXPECT_EQ(queue.stats().pending, 1u);
    auto third = queue.submit([] { return 3; });
    auto overflow = queue.submit([] {});
    EXPECT_EQ(queue.stats().pending, 2u);
    EXPECT_EQ(queue.stats().rejected_full, 1u);
    EXPECT_TRUE(queue.cancel(second.id));
    EXPECT_EQ(second.future.wait_for(std::chrono::seconds(0)), std::future_status::ready);
    EXPECT_EQ(queue.stats().pending, 1u);
    release.set_value();
  });
  EXPECT_TRUE(queue.drain());
  worker.join();
  EXPECT_FALSE(queue.cancel(second.id));
  EXPECT_NO_THROW(first.future.get());
  ASSERT_EQ(second.future.wait_for(std::chrono::seconds(0)), std::future_status::ready);
  EXPECT_THROW(second.future.get(), std::runtime_error);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(queue.stats().cancelled, 1u);
  EXPECT_EQ(queue.stats().executed, 1u);
  EXPECT_TRUE(queue.drain());
  EXPECT_EQ(queue.stats().executed, 2u);
}

TEST(CommandQueueTest, CloseRejectsUnclaimedWorkBeforeRunningTaskReturns) {
  CommandQueue queue(2);
  std::promise<void> entered, release;
  auto first = queue.submit([&] {
    entered.set_value();
    release.get_future().wait();
  });
  int calls = 0;
  auto other = queue.submit([&] { ++calls; });
  std::thread closer([&] {
    entered.get_future().wait();
    queue.close();
    EXPECT_EQ(other.wait_for(std::chrono::seconds(0)), std::future_status::ready);
    release.set_value();
  });
  EXPECT_TRUE(queue.drain());
  closer.join();
  EXPECT_NO_THROW(first.get());
  ASSERT_EQ(other.wait_for(std::chrono::seconds(0)), std::future_status::ready);
  EXPECT_THROW(other.get(), CommandQueue::Rejected);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(queue.stats().dropped_on_close, 1u);
}

TEST(CommandQueueTest, BudgetKeepsOlderWorkAheadOfNewArrivalsWithinCapacity) {
  CommandQueue queue(2);
  std::string order;
  std::future<void> third, overflow;
  auto first = queue.submit([&] {
    third = queue.submit([&] { order += "C"; });
    overflow = queue.submit([&] { order += "D"; });
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
  });
  auto second = queue.submit([&] { order += "B"; });
  EXPECT_TRUE(queue.drain(1));
  EXPECT_EQ(queue.stats().pending, 2u);
  EXPECT_TRUE(order.empty());
  EXPECT_TRUE(queue.drain());
  EXPECT_EQ(order, "BC");
  EXPECT_NO_THROW(first.get());
  EXPECT_NO_THROW(second.get());
  EXPECT_NO_THROW(third.get());
  EXPECT_THROW(overflow.get(), CommandQueue::Rejected);
}

TEST(CommandQueueTest, RejectedSubmissionDoesNotConsumeIdsOrStampExecution) {
  CommandQueue queue(1);
  auto first = queue.submit_tracked([] { return 1; });
  CommandQueue::Execution execution;
  auto overflow = queue.submit_tracked([] { return 2; }, &execution);
  EXPECT_EQ(overflow.id, 0u);
  EXPECT_THROW(overflow.future.get(), CommandQueue::Rejected);
  EXPECT_TRUE(queue.cancel(execution));
  EXPECT_TRUE(queue.drain());
  EXPECT_EQ(first.future.get(), 1);
  auto next = queue.submit_tracked([] { return 7; });
  EXPECT_EQ(next.id, 2u);
  EXPECT_TRUE(queue.drain());
  EXPECT_EQ(next.future.get(), 7);
}

TEST(CommandQueueTest, CancelledExecutionRejectsLaterTrackedSubmissions) {
  CommandQueue queue(4);
  CommandQueue::Execution execution;
  auto first = queue.submit_tracked([] {}, &execution);
  EXPECT_TRUE(queue.cancel(execution));
  auto second = queue.submit_tracked([] {}, &execution);
  ASSERT_EQ(second.future.wait_for(std::chrono::seconds(0)), std::future_status::ready);
  EXPECT_THROW(second.future.get(), std::runtime_error);
  EXPECT_EQ(queue.stats().cancelled, 2u);
  EXPECT_TRUE(queue.drain());
  EXPECT_THROW(first.future.get(), std::runtime_error);
}

TEST(CommandQueueTest, SubmitDrainReturnsValuesInOrder) {
    CommandQueue q;
    auto f1 = q.submit([] { return 1; });
    auto f2 = q.submit([] { return 2; });
    auto f3 = q.submit([] { return 3; });
    q.drain();
    EXPECT_EQ(f1.get(), 1);
    EXPECT_EQ(f2.get(), 2);
    EXPECT_EQ(f3.get(), 3);
}

TEST(CommandQueueTest, VoidTaskRunsAndCompletes) {
    CommandQueue q;
    bool ran = false;
    auto f = q.submit([&ran] { ran = true; });
    q.drain();
    f.get();
    EXPECT_TRUE(ran);
}

TEST(CommandQueueTest, ExceptionPropagatesThroughFuture) {
    CommandQueue q;
    auto f = q.submit([]() -> int { throw std::runtime_error("boom"); });
    q.drain();
    EXPECT_THROW(f.get(), std::runtime_error);
}

TEST(CommandQueueTest, CrossThreadSubmitDrainedOnMainThread) {
    CommandQueue q;
    std::future<int> f1;
    std::future<int> f2;
    std::thread worker([&] {
        f1 = q.submit([] { return 10; });
        f2 = q.submit([] { return 20; });
    });
    worker.join();
    q.drain();
    EXPECT_EQ(f1.get(), 10);
    EXPECT_EQ(f2.get(), 20);
}

TEST(CommandQueueTest, TasksExecuteOnDrainingThread) {
    CommandQueue q;
    std::thread::id executed;
    auto f = q.submit([&executed] { executed = std::this_thread::get_id(); });
    std::thread drainer([&] { q.drain(); });
    const auto drainer_id = drainer.get_id();
    drainer.join();
    f.get();
    EXPECT_EQ(executed, drainer_id);
    EXPECT_NE(executed, std::this_thread::get_id());
}

TEST(CommandQueueTest, IsMainThreadFlipsAfterDrain) {
    CommandQueue q;
    EXPECT_FALSE(q.is_main_thread());
    q.drain();
    EXPECT_TRUE(q.is_main_thread());
    std::thread other([&] { EXPECT_FALSE(q.is_main_thread()); });
    other.join();
}

TEST(CommandQueueTest, EmptyDrainIsHarmless) {
    CommandQueue q;
    q.drain();
    q.drain();
    EXPECT_TRUE(q.is_main_thread());
}

TEST(CommandQueueTest, CancelRemovesQueuedTaskAndRejectsFuture) {
    CommandQueue q;
    bool ran = false;
    auto tracked = q.submit_tracked([&ran] { ran = true; });
    EXPECT_TRUE(q.cancel(tracked.id));
    q.drain();
    EXPECT_FALSE(ran);
    EXPECT_THROW(tracked.future.get(), std::runtime_error);
    EXPECT_EQ(q.stats().cancelled, 1u);
}

TEST(CommandQueueTest, CancelExecutedTaskReturnsFalse) {
    CommandQueue q;
    bool ran = false;
    auto tracked = q.submit_tracked([&ran] { ran = true; });
    q.drain();
    EXPECT_TRUE(ran);
    EXPECT_FALSE(q.cancel(tracked.id));
    tracked.future.get();
}

TEST(CommandQueueTest, CancelUnknownIdReturnsFalse) {
    CommandQueue q;
    EXPECT_FALSE(q.cancel(12345));
    EXPECT_FALSE(q.cancel(0));
}

TEST(CommandQueueTest, LastDrainAgeAdvancesAfterDrain) {
    CommandQueue q;
    EXPECT_EQ(q.last_drain_age_ms(), -1);
    q.drain();
    EXPECT_GE(q.last_drain_age_ms(), 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    EXPECT_GE(q.last_drain_age_ms(), 1);
}

TEST(CommandQueueTest, CloseClearsMainThreadBinding) {
    CommandQueue q;
    q.drain();
    ASSERT_TRUE(q.is_main_thread());
    q.close();
    EXPECT_TRUE(q.is_closed());
    EXPECT_FALSE(q.is_main_thread());
    EXPECT_FALSE(q.drain());
    EXPECT_FALSE(q.is_main_thread());
}

TEST(CommandQueueTest, ClosedQueueRejectsSubmitOnFormerMainThread) {
    CommandQueue q;
    q.drain();
    q.close();
    bool ran = false;
    auto future = q.submit([&ran] { ran = true; });
    EXPECT_FALSE(ran);
    EXPECT_THROW(future.get(), CommandQueue::Rejected);
    EXPECT_EQ(q.stats().rejected_closed, 1u);
}

TEST(CommandQueueTest, CloseRejectsPendingTasksAndClearsBinding) {
    CommandQueue q;
    auto pending = q.submit([] { return 13; });
    q.close();
    EXPECT_FALSE(q.is_main_thread());
    EXPECT_EQ(q.stats().pending, 0u);
    EXPECT_EQ(q.stats().dropped_on_close, 1u);
    EXPECT_THROW(pending.get(), CommandQueue::Rejected);
}

TEST(CommandQueueTest, AbandonedFutureDoesNotInterruptDrain) {
    CommandQueue q;
    bool second_ran = false;
    {
        auto first = q.submit_tracked([] { return 1; });
        first.future = std::future<int>();
    }
    auto second = q.submit_tracked([&second_ran] { second_ran = true; });
    EXPECT_TRUE(q.drain());
    EXPECT_TRUE(second_ran);
    EXPECT_EQ(q.stats().executed, 2u);
}

TEST(CommandQueueTest, FailedDrainDoesNotRefreshLastDrainAge) {
    CommandQueue q;
    EXPECT_TRUE(q.drain());
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    std::thread other([&] { EXPECT_FALSE(q.drain()); });
    other.join();
    EXPECT_GE(q.last_drain_age_ms(), 5);
    q.close();
    EXPECT_FALSE(q.drain());
    EXPECT_GE(q.last_drain_age_ms(), 5);
}
