#include "util/rid_registry.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace {

struct DomainAlpha {};
struct DomainBeta {};

} // namespace

TEST(RidRegistryHardeningTest, StoreHandlesAreDomainScopedAndOpaque) {
  using game_develop_autopilot::util::rid_domain_salt;
  using game_develop_autopilot::util::rid_make_handle;
  using game_develop_autopilot::util::rid_store;
  const int64_t alpha = rid_domain_salt(typeid(DomainAlpha).name());
  const int64_t beta = rid_domain_salt(typeid(DomainBeta).name());
  EXPECT_NE(alpha, beta);
  EXPECT_GT(rid_make_handle(alpha, 1), 0);
  EXPECT_GT(rid_make_handle(alpha, 2), rid_make_handle(alpha, 1));
  EXPECT_NE(rid_make_handle(alpha, 1), rid_make_handle(beta, 1));
  EXPECT_FALSE(rid_store<DomainAlpha>().contains(rid_make_handle(beta, 1)));
}

TEST(RidRegistryHardeningTest, StoreIsLockedAndNotCopyable) {
  using game_develop_autopilot::util::RidStore;
  using game_develop_autopilot::util::rid_store;
  static_assert(!std::is_copy_constructible<RidStore>::value,
                "RidStore must not be copied");
  static_assert(!std::is_copy_assignable<RidStore>::value,
                "RidStore must not be copy-assigned");
  auto &store = rid_store<DomainAlpha>();
  std::vector<std::thread> threads;
  for (int i = 0; i < 4; ++i) {
    threads.emplace_back([&store, i]() {
      for (int k = 0; k < 200; ++k) {
        EXPECT_FALSE(store.contains(static_cast<int64_t>(100000 + i * 1000 + k)));
      }
    });
  }
  for (std::thread &t : threads) t.join();
}
