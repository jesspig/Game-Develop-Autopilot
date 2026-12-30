#include <gtest/gtest.h>

#include <string>

#include "app/commands/driver.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"

namespace {

std::string temp_root() {
  std::string configured;
  if (gda::cli::platform::env_get_non_empty("GDA_TEST_TMPDIR", configured)) return configured;
  std::string current;
  std::string error;
  if (!gda::cli::platform::fs_current_directory(current, error)) return std::string(".");
  return gda::cli::platform::path_join(current, "gda_test_tmp");
}

}  // namespace

TEST(Driver, DefaultBackendIsGodotWithoutConfig) {
  EXPECT_EQ(gda::cli::app::default_backend(std::string("./missing-cli-home")), "godot");
}

TEST(Driver, WritesAndReadsDefaultBackend) {
  const std::string root = gda::cli::platform::path_join(temp_root(),
      "gda-driver-" + std::to_string(gda::cli::platform::process_current_pid()));
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(root, error)) << error;
  ASSERT_TRUE(gda::cli::app::write_default_backend(root, "godot", error)) << error;
  EXPECT_EQ(gda::cli::app::default_backend(root), "godot");
  gda::cli::platform::fs_remove_tree(root, error);
}

TEST(Driver, UnknownConfiguredBackendFallsBackAndDescribesDefault) {
  const std::string root = gda::cli::platform::path_join(temp_root(),
      "gda-driver-corrupt-" + std::to_string(gda::cli::platform::process_current_pid()));
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(root, error)) << error;
  const std::string config = gda::cli::platform::path_join(root, "config.json");
  ASSERT_TRUE(gda::cli::platform::fs_write_file(config, "{\"default_backend\":\"blender\"}", error)) << error;
  EXPECT_EQ(gda::cli::app::default_backend(root), "godot");
  gda::cli::app::CommandContext context;
  context.cli_home = root;
  EXPECT_EQ(gda::cli::app::driver_command(context, "describe", {}), 0);
  EXPECT_EQ(gda::cli::app::driver_command(context, "status", {}), 0);
  gda::cli::platform::fs_remove_tree(root, error);
}
