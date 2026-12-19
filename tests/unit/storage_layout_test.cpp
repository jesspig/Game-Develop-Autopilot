#include "core/storage/project_store.hpp"
#include "core/storage/storage_paths.hpp"
#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using game_develop_autopilot::InstallScopeState;
using game_develop_autopilot::ProjectStore;
using game_develop_autopilot::StoragePaths;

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

std::filesystem::path make_project(const std::filesystem::path &base,
                                  const std::string &name) {
  std::error_code ec;
  const std::filesystem::path project = base / name;
  std::filesystem::create_directories(project / ".gda", ec);
  {
    std::ofstream marker(project / ".gda" / "install.json", std::ios::binary);
    marker << "{\"schema_version\":1,\"scope\":\"project\",\"version\":\"dev\"}";
  }
  return project;
}

bool path_within(const std::string &path, const std::string &dir) {
  if (path.size() <= dir.size()) {
    return false;
  }
  if (path.compare(0, dir.size(), dir) != 0) {
    return false;
  }
  return path[dir.size()] == '/';
}

} // namespace

TEST(StorageLayoutTest, ProjectConfigPathLivesInProjectDirectory) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_layout_config_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = make_project(base, "Demo");
  set_store_env("GDA_HOME", (base / "user-home").u8string().c_str());

  const std::string project_dir = StoragePaths::project_dir(project.u8string());
  const std::string config =
      StoragePaths::project_config_path(project.u8string());
  EXPECT_EQ(config, project_dir + "/config.json");
  EXPECT_TRUE(path_within(config, project_dir));
  EXPECT_EQ(ProjectStore::install_state(project.u8string()),
            InstallScopeState::kProject);
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}

TEST(StorageLayoutTest, LogTraceCaptureDirsLiveInProjectDirectory) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_layout_dirs_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = make_project(base, "Demo");
  set_store_env("GDA_HOME", (base / "user-home").u8string().c_str());

  const std::string project_text = project.u8string();
  const std::string project_dir = StoragePaths::project_dir(project_text);
  EXPECT_EQ(StoragePaths::log_dir(project_text), project_dir + "/logs");
  EXPECT_EQ(StoragePaths::captures_dir(project_text),
            project_dir + "/captures");
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}

TEST(StorageLayoutTest, DifferentProjectPathsYieldDifferentProjectDirectories) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_layout_distinct_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path first = make_project(base, "First");
  const std::filesystem::path second = make_project(base, "Second");

  EXPECT_NE(StoragePaths::project_dir(first.u8string()),
            StoragePaths::project_dir(second.u8string()));
  EXPECT_NE(StoragePaths::project_config_path(first.u8string()),
            StoragePaths::project_config_path(second.u8string()));
  std::filesystem::remove_all(base, ec);
}

TEST(StorageLayoutTest, TrailingSeparatorDoesNotChangeProjectDirectory) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_layout_trailing_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = make_project(base, "Demo");
  const std::string text = project.u8string();

  EXPECT_EQ(StoragePaths::project_dir(text),
            StoragePaths::project_dir(text + "/"));
  EXPECT_EQ(StoragePaths::project_config_path(text),
            StoragePaths::project_config_path(text + "/"));
  std::filesystem::remove_all(base, ec);
}

TEST(StorageLayoutTest, EmptyProjectPathYieldsNoStoragePaths) {
  EXPECT_TRUE(StoragePaths::project_dir("").empty());
  EXPECT_TRUE(StoragePaths::project_config_path("").empty());
  EXPECT_TRUE(StoragePaths::log_dir("").empty());
  EXPECT_TRUE(StoragePaths::captures_dir("").empty());
  EXPECT_EQ(ProjectStore::install_state(""), InstallScopeState::kInvalid);
}

TEST(StorageLayoutTest, MissingMarkerYieldsNoStoragePaths) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_layout_missing_marker_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = base / "NoMarker";
  std::filesystem::create_directories(project, ec);
  ASSERT_FALSE(ec);
  set_store_env("GDA_HOME", (base / "user-home").u8string().c_str());

  const std::string text = project.u8string();
  EXPECT_EQ(ProjectStore::install_state(text), InstallScopeState::kInvalid);
  EXPECT_TRUE(StoragePaths::project_dir(text).empty());
  EXPECT_TRUE(StoragePaths::project_config_path(text).empty());
  EXPECT_TRUE(StoragePaths::log_dir(text).empty());
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}