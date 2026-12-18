#include "core/storage/project_store.hpp"
#include "core/storage/storage_paths.hpp"
#include "support/test_temp.hpp"
#include "core/path_util.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using game_develop_autopilot::ProjectStore;

namespace {

void set_store_env(const char *name, const char *value) {
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}

void unset_store_env(const char *name) {
#ifdef _WIN32
  _putenv_s(name, "");
#else
  unsetenv(name);
#endif
}

} // namespace

TEST(ProjectStoreTest, SameNameDifferentPathYieldsDifferentDirectory) {
  const std::string first = ProjectStore::project_dir_name("Demo", "C:/a/Demo");
  const std::string second =
      ProjectStore::project_dir_name("Demo", "D:/b/Demo");
  EXPECT_NE(first, second);
}

TEST(ProjectStoreTest, RenameKeepsDirectoryUnchanged) {
  const std::string before =
      ProjectStore::project_dir_name("OldName", "C:/projects/Demo");
  const std::string after =
      ProjectStore::project_dir_name("NewName", "C:/projects/Demo");
  EXPECT_EQ(before, after);
}

TEST(ProjectStoreTest, DirectoryNameUsesPathBasename) {
  const std::string dir =
      ProjectStore::project_dir_name("Ignored", "C:/projects/Demo");
  EXPECT_NE(dir.find("Demo"), std::string::npos);
  EXPECT_EQ(dir.find("Ignored"), std::string::npos);
}

TEST(ProjectStoreTest, ReplacesIllegalCharactersInDirectoryName) {
  const std::string dir =
      ProjectStore::project_dir_name("ignored", "C:/projects/My:Game*?");
  EXPECT_EQ(dir.find(':'), std::string::npos);
  EXPECT_EQ(dir.find('*'), std::string::npos);
  EXPECT_EQ(dir.find('?'), std::string::npos);
  EXPECT_NE(dir.find("My_Game"), std::string::npos);
}

TEST(ProjectStoreTest, TruncatesLongProjectName) {
  const std::string long_name(80, 'x');
  EXPECT_EQ(ProjectStore::sanitize_project_name(long_name).size(), 40u);
}

TEST(ProjectStoreTest, PathHashIsStableAcrossSeparatorStyles) {
  EXPECT_EQ(ProjectStore::project_path_hash("C:\\projects\\Demo"),
            ProjectStore::project_path_hash("C:/projects/Demo"));
  EXPECT_NE(ProjectStore::project_path_hash("C:/projects/Demo"),
            ProjectStore::project_path_hash("C:/projects/Other"));
  EXPECT_EQ(ProjectStore::project_path_hash("C:/projects/Demo").size(), 8u);
}

TEST(ProjectStoreTest, DirectoryNameEndsWithPathHash) {
  const std::string path = "C:/projects/Demo";
  const std::string hash = ProjectStore::project_path_hash(path);
  const std::string dir = ProjectStore::project_dir_name("Demo", path);
  ASSERT_GT(dir.size(), hash.size());
  EXPECT_EQ(dir.substr(dir.size() - hash.size() - 1), "-" + hash);
}

TEST(ProjectStoreTest, RootLayoutFollowsHomeOverride) {
  set_store_env("GDA_HOME", "C:/gda/home");
  const std::string root = "C:/gda/home/.game-develop-autopilot";
  const std::string project =
      root + "/projects/" +
      ProjectStore::project_dir_name("", "C:/projects/Demo");

  EXPECT_EQ(ProjectStore::root_dir(), root);
  EXPECT_EQ(ProjectStore::global_config_path(), root + "/config.json");
  EXPECT_TRUE(ProjectStore::instance_file_paths().empty());
  EXPECT_EQ(ProjectStore::project_dir("Demo", "C:/projects/Demo"), project);
  EXPECT_EQ(ProjectStore::instance_dir("C:/projects/Demo"),
            project + "/instances");
  EXPECT_EQ(ProjectStore::project_config_path("C:/projects/Demo"),
            project + "/config.json");
  unset_store_env("GDA_HOME");
}

TEST(ProjectStoreTest, InstanceFilePathsEnumerateOnlyJsonFiles) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_store_paths_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  std::filesystem::create_directories(base, ec);
  ASSERT_FALSE(ec);
  set_store_env("GDA_HOME", base.u8string().c_str());
  const std::filesystem::path store_root = game_develop_autopilot::to_fs_path(ProjectStore::root_dir());
  const std::filesystem::path first = store_root / "projects" / "alpha" / "instances";
  const std::filesystem::path second = store_root / "projects" / "beta" / "instances";
  std::filesystem::create_directories(first, ec);
  std::filesystem::create_directories(second, ec);
  { std::ofstream(first / "one.json", std::ios::binary) << "{}"; }
  { std::ofstream(second / "two.json", std::ios::binary) << "{}"; }
  { std::ofstream(second / "ignore.txt", std::ios::binary) << "x"; }

  const std::vector<std::string> paths = ProjectStore::instance_file_paths();
  EXPECT_EQ(paths.size(), 2u);

  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}
TEST(ProjectStoreTest, ProjectInstallKeepsAllManagedPathsInsideProject) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_scope_paths_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = base / "My Game";
  const std::filesystem::path global = base / "user-home";
  const std::filesystem::path data = project / ".gda";
  std::filesystem::create_directories(data / "instances", ec);
  ASSERT_FALSE(ec);
  std::filesystem::create_directories(global, ec);
  { std::ofstream(project / "project.godot", std::ios::binary) << "config_version=5\n"; }
  { std::ofstream(data / "install.json", std::ios::binary) << "{\"schema_version\":1,\"scope\":\"project\",\"version\":\"dev\"}"; }
  { std::ofstream(data / "instances" / "local.json", std::ios::binary) << "{}"; }
  const std::string project_text = project.u8string();
  set_store_env("GDA_HOME", global.u8string().c_str());
  EXPECT_EQ(ProjectStore::install_state(project_text), game_develop_autopilot::InstallScopeState::kProject);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(ProjectStore::root_dir_for_project(project_text)), data);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(ProjectStore::project_dir("Ignored", project_text)), data);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(ProjectStore::project_config_path(project_text)), data / "config.json");
  EXPECT_EQ(game_develop_autopilot::to_fs_path(ProjectStore::instance_dir(project_text)), data / "instances");
  EXPECT_EQ(ProjectStore::instance_file_paths(project_text).size(), 1u);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(game_develop_autopilot::StoragePaths::log_dir(project_text)), data / "logs");
  EXPECT_EQ(game_develop_autopilot::to_fs_path(game_develop_autopilot::StoragePaths::trace_dir(project_text)), data / "traces");
  EXPECT_EQ(game_develop_autopilot::to_fs_path(game_develop_autopilot::StoragePaths::captures_dir(project_text)), data / "captures");
  EXPECT_TRUE(ProjectStore::root_dir().find(global.u8string()) != std::string::npos);
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}

TEST(ProjectStoreTest, InvalidProjectMarkerNeverFallsBackToGlobalStorage) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_scope_invalid_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = base / "Broken";
  std::filesystem::create_directories(project / ".gda", ec);
  ASSERT_FALSE(ec);
  { std::ofstream(project / "project.godot", std::ios::binary) << "config_version=5\n"; }
  { std::ofstream(project / ".gda" / "install.json", std::ios::binary) << "{\"scope\":\"global\"}"; }
  set_store_env("GDA_HOME", base.u8string().c_str());
  const std::string text = project.u8string();
  EXPECT_EQ(ProjectStore::install_state(text), game_develop_autopilot::InstallScopeState::kInvalid);
  EXPECT_TRUE(ProjectStore::root_dir_for_project(text).empty());
  EXPECT_TRUE(ProjectStore::project_dir("X", text).empty());
  EXPECT_TRUE(ProjectStore::project_config_path(text).empty());
  EXPECT_TRUE(ProjectStore::instance_file_paths(text).empty());
  EXPECT_TRUE(game_develop_autopilot::StoragePaths::log_dir(text).empty());
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}