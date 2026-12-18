#include "core/export_guard.hpp"

#include <gtest/gtest.h>

namespace {

TEST(ExportStateGuardTest, BlocksOnlyWhileExporting) {
  game_develop_autopilot::ExportState state;
  EXPECT_FALSE(game_develop_autopilot::ExportGuard::is_exporting());
  {
    game_develop_autopilot::ExportState::Scope scope(state);
    EXPECT_TRUE(state.exporting());
    EXPECT_TRUE(game_develop_autopilot::ExportGuard::is_exporting());
  }
  EXPECT_FALSE(state.exporting());
  EXPECT_FALSE(game_develop_autopilot::ExportGuard::is_exporting());
}

} // namespace
