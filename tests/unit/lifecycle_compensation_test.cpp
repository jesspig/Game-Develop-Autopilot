#include "composition/lifecycle_compensation.hpp"

#include <gtest/gtest.h>

namespace compensation =
    game_develop_autopilot::composition::lifecycle_compensation;

TEST(LifecycleCompensationTest, CommittedActionDetectedByVersionChange) {
  EXPECT_FALSE(compensation::action_committed(7, 7));
  EXPECT_TRUE(compensation::action_committed(7, 8));
  EXPECT_TRUE(compensation::action_committed(9, 7));
}

TEST(LifecycleCompensationTest, CreateCleanupRunsEvenWhenUndoFails) {
  const auto failed =
      compensation::plan_create_compensation(true, true, true);
  EXPECT_TRUE(failed.attempt_undo);
  EXPECT_TRUE(failed.detach_from_parent);
  EXPECT_TRUE(failed.queue_free);

  const auto orphan =
      compensation::plan_create_compensation(true, true, false);
  EXPECT_TRUE(orphan.attempt_undo);
  EXPECT_FALSE(orphan.detach_from_parent);
  EXPECT_TRUE(orphan.queue_free);

  const auto freed =
      compensation::plan_create_compensation(true, false, false);
  EXPECT_TRUE(freed.attempt_undo);
  EXPECT_FALSE(freed.detach_from_parent);
  EXPECT_FALSE(freed.queue_free);

  const auto not_committed =
      compensation::plan_create_compensation(false, true, true);
  EXPECT_FALSE(not_committed.attempt_undo);
  EXPECT_TRUE(not_committed.detach_from_parent);
}

TEST(LifecycleCompensationTest, DeleteRestoresSceneOnlyWhenUndoDidNot) {
  const auto failed =
      compensation::plan_delete_compensation(true, false, true);
  EXPECT_TRUE(failed.attempt_undo);
  EXPECT_TRUE(failed.restore_scene);

  const auto restored =
      compensation::plan_delete_compensation(true, true, true);
  EXPECT_TRUE(restored.attempt_undo);
  EXPECT_FALSE(restored.restore_scene);

  const auto no_action =
      compensation::plan_delete_compensation(false, false, true);
  EXPECT_FALSE(no_action.attempt_undo);
  EXPECT_TRUE(no_action.restore_scene);

  const auto lost =
      compensation::plan_delete_compensation(true, false, false);
  EXPECT_TRUE(lost.attempt_undo);
  EXPECT_FALSE(lost.restore_scene);
}
