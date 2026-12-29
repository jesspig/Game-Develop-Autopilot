#include "runtime/game_cancel_guard.hpp"

#include <gtest/gtest.h>

#include <functional>
#include <unordered_map>

namespace cancel_guard = game_develop_autopilot::runtime::game_bridge;

TEST(GameCancelGuardTest, ExpiredObjectIsNotCancelled) {
  std::unordered_map<int, int> objects = {{1, 100}};
  int cancelled = 0;
  auto lookup = [&](int id) -> int * {
    auto it = objects.find(id);
    return it == objects.end() ? nullptr : &it->second;
  };
  auto handler = cancel_guard::make_id_cancel_handler<int, int>(
      1, lookup, [&](int *value) {
        if (value) ++cancelled;
      });
  objects.clear();
  handler();
  EXPECT_EQ(cancelled, 0);
}

TEST(GameCancelGuardTest, LiveObjectIsCancelled) {
  std::unordered_map<int, int> objects = {{1, 100}};
  int cancelled = 0;
  auto lookup = [&](int id) -> int * {
    auto it = objects.find(id);
    return it == objects.end() ? nullptr : &it->second;
  };
  auto handler = cancel_guard::make_id_cancel_handler<int, int>(
      1, lookup, [&](int *value) {
        if (value) ++cancelled;
      });
  handler();
  EXPECT_EQ(cancelled, 1);
}
