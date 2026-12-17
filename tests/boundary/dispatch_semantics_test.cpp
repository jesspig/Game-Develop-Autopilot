#include "core/command_queue.hpp"

#include <gtest/gtest.h>

using game_develop_autopilot::CommandQueue;

TEST(DispatchSemanticsTest, QueueRejectionCarriesTheDedicatedExceptionType) {
  CommandQueue queue;
  queue.close();

  auto submission = queue.submit_tracked([] { return 1; });
  EXPECT_THROW(submission.future.get(), CommandQueue::Rejected);
}

TEST(DispatchSemanticsTest, FullQueueRejectsWorkWithoutDisplacingPendingTask) {
  CommandQueue queue(1);
  int calls = 0;
  auto accepted = queue.submit([&] { return ++calls; });
  auto rejected = queue.submit([&] { return ++calls; });
  queue.drain();
  EXPECT_THROW(rejected.get(), CommandQueue::Rejected);
  EXPECT_EQ(accepted.get(), 1);
  EXPECT_EQ(calls, 1);
  EXPECT_EQ(queue.stats().rejected_full, 1u);
}

TEST(DispatchSemanticsTest, CancellationRemovesPendingWorkExactlyOnce) {
  CommandQueue queue;
  CommandQueue::Execution execution;
  int calls = 0;
  auto work = queue.submit_tracked([&] { ++calls; }, &execution);
  EXPECT_TRUE(queue.cancel(execution));
  EXPECT_FALSE(queue.cancel(execution));
  queue.drain();
  EXPECT_THROW(work.future.get(), std::runtime_error);
  EXPECT_EQ(calls, 0);
  EXPECT_EQ(queue.stats().cancelled, 1u);
}
