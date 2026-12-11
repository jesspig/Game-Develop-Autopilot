#include <gtest/gtest.h>

#include <string>

#include "backends/backend.hpp"

TEST(BackendRegistry, DefaultBackendIsGodot) {
  EXPECT_EQ(gda::cli::backends::kDefaultBackend, "godot");
  EXPECT_EQ(gda::cli::backends::kBackendEnv, "GDA_BACKEND");
  ASSERT_EQ(gda::cli::backends::kBackendCount, 1u);
  EXPECT_EQ(std::string(gda::cli::backends::kBackendNames[0]), "godot");
}

TEST(BackendRegistry, OnlyGodotRegistered) {
  EXPECT_NE(gda::cli::backends::find_backend("godot"), nullptr);
  EXPECT_EQ(gda::cli::backends::find_backend("blender"), nullptr);
}
