#include "util/rid_registry.hpp"

#include <gtest/gtest.h>

namespace {

struct RenderDomainTag {};

TEST(RuntimeBudgetTest, RidStoreOwnershipLookup) {
  auto &store = game_develop_autopilot::util::rid_store<RenderDomainTag>();
  EXPECT_FALSE(store.contains(123456789));
  EXPECT_FALSE(store.erase(123456789));
}

}
