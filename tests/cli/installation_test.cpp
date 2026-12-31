#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/target/installation.hpp"
#include "services/target/plugin_index.hpp"

namespace {

using namespace gda::cli::services::target;

class InstallationTest : public ::testing::Test {
 protected:
  void SetUp() override {
    std::string cwd;
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_current_directory(cwd, error)) << error;
    root_ = gda::cli::platform::path_join(gda::cli::platform::path_absolute(cwd),
        "gda_test_tmp/installation-" + std::to_string(gda::cli::platform::process_current_pid()));
    std::filesystem::remove_all(root_);
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(root_, error)) << error;
  }
  void TearDown() override { std::filesystem::remove_all(root_); }
  void touch(const std::string& path, const std::string& text) {
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(gda::cli::platform::path_parent(path), error)) << error;
    ASSERT_TRUE(gda::cli::platform::fs_write_file(path, text, error)) << error;
  }
  std::string root_;
};

TEST_F(InstallationTest, RejectsMissingMalformedAndWrongScopeMarkers) {
  const std::string project = gda::cli::platform::path_join(root_, "godot");
  touch(gda::cli::platform::path_join(project, "project.godot"), "config_version=5");
  EXPECT_EQ(project_install_state(project), InstallState::kInvalid);
  EXPECT_EQ(project_install_state(""), InstallState::kInvalid);
  const std::string marker = gda::cli::platform::path_join(project, ".gda/install.json");
  touch(marker, "{broken");
  EXPECT_EQ(project_install_state(project), InstallState::kInvalid);
  touch(marker, R"({"schema_version":1,"scope":"global"})");
  EXPECT_EQ(project_install_state(project), InstallState::kInvalid);
  touch(marker, R"({"schema_version":1,"scope":"project","version":"dev"})");
  EXPECT_EQ(project_install_state(project), InstallState::kProject);
}

TEST_F(InstallationTest, FindsProjectFromNestedDirectoryAndStopsAtMissingProject) {
  const std::string project = gda::cli::platform::path_join(root_, "nested game");
  const std::string deeper = gda::cli::platform::path_join(project, "scenes/ui");
  touch(gda::cli::platform::path_join(project, "project.godot"), "config_version=5");
  std::string found;
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(deeper, found));
  EXPECT_TRUE(find_godot_project_root(deeper, found));
  EXPECT_EQ(gda::cli::platform::path_key(found), gda::cli::platform::path_key(project));
  EXPECT_FALSE(find_godot_project_root(root_, found));
}

TEST_F(InstallationTest, BindsExecutableOwnerAndRejectsInvalidMarker) {
  const std::string project = gda::cli::platform::path_join(root_, "game");
  const std::string exe = gda::cli::platform::path_join(project, ".gda/bin/gda.exe");
  touch(gda::cli::platform::path_join(project, "project.godot"), "config_version=5");
  touch(exe, "binary");
  InstallationContext context = inspect_executable(exe);
  EXPECT_FALSE(context.project_local);
  EXPECT_FALSE(context.error.empty());
  touch(gda::cli::platform::path_join(project, ".gda/install.json"), R"({"schema_version":1,"scope":"project"})");
  context = inspect_executable(exe);
  EXPECT_TRUE(context.project_local);
  EXPECT_TRUE(context.error.empty());
  EXPECT_EQ(gda::cli::platform::path_key(context.project_root), gda::cli::platform::path_key(project));
  EXPECT_EQ(gda::cli::platform::path_key(context.root), gda::cli::platform::path_key(gda::cli::platform::path_join(project, ".gda")));
  touch(gda::cli::platform::path_join(project, ".gda/install.json"), "invalid");
  context = inspect_executable(exe);
  EXPECT_FALSE(context.error.empty());
  EXPECT_FALSE(context.project_local);
}

TEST_F(InstallationTest, RejectsExecutableOutsideProjectLayout) {
  const std::string exe = gda::cli::platform::path_join(root_, "build/gda.exe");
  touch(exe, "binary");
  const InstallationContext context = inspect_executable(exe);
  EXPECT_FALSE(context.project_local);
  EXPECT_TRUE(context.root.empty());
  EXPECT_FALSE(context.error.empty());
  EXPECT_TRUE(plugin_index_root().empty() || !context.project_local);
}

TEST_F(InstallationTest, ReadsProjectLocalInstanceIndexWithoutProjectDirectory) {
  const std::string store = gda::cli::platform::path_join(root_, ".gda");
  const std::string payload = R"({"instance_id":"local-1","project_path":"/game","port":23456,"pid":42})";
  touch(gda::cli::platform::path_join(store, "instances/local.json"), payload);
  touch(gda::cli::platform::path_join(store, "instances/note.txt"), "ignored");
  std::vector<PluginInstanceRecord> records;
  EXPECT_TRUE(read_plugin_instance_index(store, records));
  ASSERT_EQ(records.size(), 1u);
  EXPECT_EQ(records[0].instance_id, "local-1");
}

TEST_F(InstallationTest, AcceptsUnityProjectMarkerAndFindsUnityProjectRoot) {
  const std::string project = gda::cli::platform::path_join(root_, "unity game");
  const std::string deeper = gda::cli::platform::path_join(project, "Assets/Scripts");
  touch(gda::cli::platform::path_join(project, "ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.6.11f1");
  touch(gda::cli::platform::path_join(project, ".gda/install.json"), R"({"schema_version":1,"scope":"project"})");
  EXPECT_EQ(project_install_state(project), InstallState::kProject);
  std::string found;
  EXPECT_TRUE(find_godot_project_root(deeper, found));
  EXPECT_EQ(gda::cli::platform::path_key(found), gda::cli::platform::path_key(project));
  const std::string exe = gda::cli::platform::path_join(project, ".gda/bin/gda.exe");
  touch(exe, "binary");
  const InstallationContext context = inspect_executable(exe);
  EXPECT_TRUE(context.project_local);
  EXPECT_TRUE(context.error.empty());
  EXPECT_EQ(gda::cli::platform::path_key(context.project_root), gda::cli::platform::path_key(project));
}

}  // namespace