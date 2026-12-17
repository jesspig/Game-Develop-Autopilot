#include <gtest/gtest.h>

namespace game_develop_autopilot {
namespace resource_ops {
bool uid_needs_add(bool already_registered);
} // namespace resource_ops
} // namespace game_develop_autopilot

TEST(UidGuardTest, RegistersIdThatIsNotInTheTable) {
  EXPECT_TRUE(game_develop_autopilot::resource_ops::uid_needs_add(false));
}

TEST(UidGuardTest, UpdatesIdThatIsAlreadyInTheTable) {
  EXPECT_FALSE(game_develop_autopilot::resource_ops::uid_needs_add(true));
}
