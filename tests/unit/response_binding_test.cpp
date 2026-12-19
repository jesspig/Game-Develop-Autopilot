#include "runtime/response_binding.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

namespace binding = game_develop_autopilot::runtime::response_binding;

TEST(ResponseBindingTest, FullCapacityRejectsNewRequestWithoutLosingInFlight) {
  binding::Registry registry;
  EXPECT_EQ(registry.limit(), binding::kDefaultMaxResponseBindings);
  for (int64_t id = 1; id <= 512; ++id) {
    ASSERT_TRUE(registry.record(id, "op" + std::to_string(id), id == 1))
        << "request " << id;
  }
  EXPECT_EQ(registry.size(), 512u);
  EXPECT_FALSE(registry.record(513, "overflow", false));
  EXPECT_EQ(registry.size(), 512u);
  EXPECT_EQ(registry.find(513), nullptr);
  auto *oldest = registry.find(1);
  ASSERT_NE(oldest, nullptr);
  EXPECT_EQ(oldest->op, "op1");
  EXPECT_TRUE(oldest->is_cancel);
  auto *latest = registry.find(512);
  ASSERT_NE(latest, nullptr);
  EXPECT_EQ(latest->op, "op512");
  EXPECT_FALSE(latest->is_cancel);
}

TEST(ResponseBindingTest, SendRemovalFreesCapacityAndPreservesOtherMetadata) {
  binding::Registry registry(2);
  EXPECT_TRUE(registry.record(1, "first", false));
  EXPECT_TRUE(registry.record(2, "second", true));
  EXPECT_FALSE(registry.record(3, "third", false));
  EXPECT_TRUE(registry.erase(1));
  EXPECT_FALSE(registry.erase(1));
  EXPECT_EQ(registry.find(1), nullptr);
  EXPECT_TRUE(registry.record(3, "third", false));
  EXPECT_EQ(registry.size(), 2u);
  auto *second = registry.find(2);
  ASSERT_NE(second, nullptr);
  EXPECT_EQ(second->op, "second");
  EXPECT_TRUE(second->is_cancel);
  auto *third = registry.find(3);
  ASSERT_NE(third, nullptr);
  EXPECT_EQ(third->op, "third");
}

TEST(ResponseBindingTest, ZeroIdIsNotTrackedAndDoesNotConsumeCapacity) {
  binding::Registry registry(1);
  EXPECT_TRUE(registry.record(0, "noop", true));
  EXPECT_EQ(registry.size(), 0u);
  EXPECT_TRUE(registry.record(7, "real", false));
  EXPECT_FALSE(registry.record(8, "overflow", false));
}

TEST(ResponseBindingTest, ReRecordingSameIdUpdatesMetadataWithoutGrowth) {
  binding::Registry registry(2);
  EXPECT_TRUE(registry.record(1, "old", false));
  EXPECT_TRUE(registry.record(2, "other", false));
  EXPECT_TRUE(registry.record(1, "new", true));
  EXPECT_EQ(registry.size(), 2u);
  auto *updated = registry.find(1);
  ASSERT_NE(updated, nullptr);
  EXPECT_EQ(updated->op, "new");
  EXPECT_TRUE(updated->is_cancel);
}
