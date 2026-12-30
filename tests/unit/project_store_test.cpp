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

using game_develop_autopilot::InstallScopeState;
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

std::filesystem::path make_project(const std::filesystem::path &base,
                                  const std::string &name) {
  const std::filesystem::path project = base / name;
  std::error_code ec;
  std::filesystem::create_directories(project / ".gda" / "instances", ec);
  {
    std::ofstream marker(project / ".gda" / "install.json", std::ios::binary);
    marker << "{\"schema_version\":1,\"scope\":\"project\",\"version\":\"dev\"}";
  }
  return project;
}

class ScopedCurrentDirectory {
 public:
  ScopedCurrentDirectory() : original_(std::filesystem::current_path()) {}

  ~ScopedCurrentDirectory() {
    std::error_code ec;
    std::filesystem::current_path(original_, ec);
  }

  ScopedCurrentDirectory(const ScopedCurrentDirectory&) = delete;
  ScopedCurrentDirectory& operator=(const ScopedCurrentDirectory&) = delete;

 private:
  std::filesystem::path original_;
};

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
#ifdef _WIN32
  EXPECT_EQ(ProjectStore::project_path_hash("C:\\projects\\Demo"),
            ProjectStore::project_path_hash("C:/projects/Demo"));
#endif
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

TEST(ProjectStoreTest, EmptyProjectPathIsInvalidAndNeverTouchesHome) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_store_empty_path_test";
  const std::filesystem::path home = base / "user-home";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  std::filesystem::create_directories(home, ec);
  ASSERT_FALSE(ec);
  set_store_env("GDA_HOME", home.u8string().c_str());

  EXPECT_EQ(ProjectStore::install_state(""), InstallScopeState::kInvalid);
  EXPECT_TRUE(ProjectStore::root_dir_for_project("").empty());
  EXPECT_TRUE(ProjectStore::project_dir("Demo", "").empty());
  EXPECT_TRUE(ProjectStore::project_config_path("").empty());
  EXPECT_TRUE(ProjectStore::instance_file_paths().empty());
  EXPECT_FALSE(std::filesystem::exists(home / ".game-develop-autopilot"));
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}

TEST(ProjectStoreTest, ProjectPathsStayInsideProjectAndIgnoreHome) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_scope_paths_test";
  const std::filesystem::path home = base / "user-home";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  std::filesystem::create_directories(home, ec);
  const std::filesystem::path project = make_project(base, "My Game");
  const std::filesystem::path data = project / ".gda";
  const std::string project_text = project.u8string();
  set_store_env("GDA_HOME", home.u8string().c_str());

  EXPECT_EQ(ProjectStore::install_state(project_text),
            InstallScopeState::kProject);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(
                ProjectStore::root_dir_for_project(project_text)),
            data);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(
                ProjectStore::project_dir("Ignored", project_text)),
            data);
  EXPECT_EQ(game_develop_autopilot::to_fs_path(
                ProjectStore::project_config_path(project_text)),
            data / "config.json");
  EXPECT_EQ(game_develop_autopilot::to_fs_path(
                ProjectStore::instance_dir(project_text)),
            data / "instances");
  EXPECT_EQ(game_develop_autopilot::to_fs_path(
                game_develop_autopilot::StoragePaths::log_dir(project_text)),
            data / "logs");
  EXPECT_FALSE(std::filesystem::exists(home / ".game-develop-autopilot"));
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}

TEST(ProjectStoreTest, InstanceFilePathsEnumerateOnlyProjectJsonFiles) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_store_paths_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = make_project(base, "Demo");
  const std::filesystem::path instances = project / ".gda" / "instances";
  { std::ofstream(instances / "one.json", std::ios::binary) << "{}"; }
  { std::ofstream(instances / "two.json", std::ios::binary) << "{}"; }
  { std::ofstream(instances / "ignore.txt", std::ios::binary) << "x"; }

  const std::vector<std::string> paths =
      ProjectStore::instance_file_paths(project.u8string());
  EXPECT_EQ(paths.size(), 2u);
  EXPECT_TRUE(ProjectStore::instance_file_paths().empty());
  std::filesystem::remove_all(base, ec);
}

TEST(ProjectStoreTest, InvalidProjectMarkerNeverFallsBackToGlobalStorage) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_scope_invalid_test";
  const std::filesystem::path home = base / "user-home";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = base / "Broken";
  std::filesystem::create_directories(project / ".gda", ec);
  std::filesystem::create_directories(home, ec);
  ASSERT_FALSE(ec);
  { std::ofstream(project / "project.godot", std::ios::binary) << "config_version=5\n"; }
  { std::ofstream(project / ".gda" / "install.json", std::ios::binary) << "{\"scope\":\"global\"}"; }
  set_store_env("GDA_HOME", home.u8string().c_str());
  const std::string text = project.u8string();
  EXPECT_EQ(ProjectStore::install_state(text), InstallScopeState::kInvalid);
  EXPECT_TRUE(ProjectStore::root_dir_for_project(text).empty());
  EXPECT_TRUE(ProjectStore::project_dir("X", text).empty());
  EXPECT_TRUE(ProjectStore::project_config_path(text).empty());
  EXPECT_TRUE(ProjectStore::instance_file_paths(text).empty());
  EXPECT_TRUE(game_develop_autopilot::StoragePaths::log_dir(text).empty());
  EXPECT_FALSE(std::filesystem::exists(home / ".game-develop-autopilot"));
  unset_store_env("GDA_HOME");
  std::filesystem::remove_all(base, ec);
}

TEST(ProjectStoreTest, MalformedMarkerDocumentsAreRejected) {
  const std::filesystem::path base =
      gda_test::test_temp_root() / "gda_project_store_marker_contents_test";
  std::error_code ec;
  std::filesystem::remove_all(base, ec);
  const std::filesystem::path project = make_project(base, "Marker");
  const std::filesystem::path marker = project / ".gda" / "install.json";

  for (const char* content : {"{broken", "", "[]", "\"text\"", "null", "{}"}) {
    { std::ofstream out(marker, std::ios::binary | std::ios::trunc); out << content; }
    const std::string text = project.u8string();
    EXPECT_EQ(ProjectStore::install_state(text), InstallScopeState::kInvalid) << content;
    EXPECT_TRUE(ProjectStore::root_dir_for_project(text).empty()) << content;
    EXPECT_TRUE(ProjectStore::instance_file_paths(text).empty()) << content;
  }
  std::filesystem::remove_all(base, ec);
}

TEST(ProjectStoreTest, InvalidProjectPathsNeverScanCurrentDirectoryInstances) {
  const std::filesystem::path trap =
      gda_test::test_temp_root() / "gda_project_store_cwd_trap";
  std::error_code ec;
  std::filesystem::remove_all(trap, ec);
  const std::filesystem::path instances = trap / "instances";
  std::filesystem::create_directories(instances, ec);
  ASSERT_FALSE(ec);
  { std::ofstream(instances / "x.json", std::ios::binary) << "{}"; }

  const std::filesystem::path missing_marker = trap / "missing-marker";
  std::filesystem::create_directories(missing_marker, ec);
  ASSERT_FALSE(ec);
  const std::filesystem::path broken_marker = trap / "broken-marker";
  std::filesystem::create_directories(broken_marker / ".gda", ec);
  ASSERT_FALSE(ec);
  { std::ofstream(broken_marker / ".gda" / "install.json", std::ios::binary) << "{broken"; }

  {
    ScopedCurrentDirectory scoped;
    std::filesystem::current_path(trap, ec);
    ASSERT_FALSE(ec);
    ASSERT_TRUE(std::filesystem::exists(instances / "x.json"));

    EXPECT_TRUE(ProjectStore::instance_file_paths().empty());
    EXPECT_TRUE(ProjectStore::instance_file_paths("").empty());
    EXPECT_TRUE(ProjectStore::instance_file_paths(missing_marker.u8string()).empty());
    EXPECT_TRUE(ProjectStore::instance_file_paths(broken_marker.u8string()).empty());
  }
  std::filesystem::remove_all(trap, ec);
}
