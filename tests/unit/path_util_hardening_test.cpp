#include "core/path_util.hpp"
#include "support/source_tree.hpp"
#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using game_develop_autopilot::atomic_temp_path;
using game_develop_autopilot::normalize_path_separators;
using game_develop_autopilot::parent_dir;
using game_develop_autopilot::write_file_atomically;

namespace {

std::string current_pid_text() {
#ifdef _WIN32
  return std::to_string(static_cast<unsigned long long>(_getpid()));
#else
  return std::to_string(static_cast<unsigned long long>(getpid()));
#endif
}

} // namespace

TEST(PathUtilHardeningTest, ParentDirStopsAtWindowsDriveRoot) {
  EXPECT_EQ(parent_dir("C:/dir/file", 1), "C:/dir");
  EXPECT_EQ(parent_dir("C:/dir/file", 2), "C:/");
  EXPECT_EQ(parent_dir("C:/dir/file", 3), "C:/");
  EXPECT_EQ(parent_dir("C:/", 1), "C:/");
#ifdef _WIN32
  EXPECT_EQ(parent_dir("C:\\dir\\file", 2), "C:/");
#endif
  EXPECT_EQ(parent_dir("/a/b", 1), "/a");
  EXPECT_EQ(parent_dir("/a/b", 2), "/");
  EXPECT_EQ(parent_dir("/a/b", 3), "/");
}

TEST(PathUtilHardeningTest, AtomicTempPathCarriesProcessIdentity) {
  const std::string path = atomic_temp_path("latest.json", 7);
  EXPECT_NE(path.find(".tmp-"), std::string::npos);
  EXPECT_NE(path.find("-" + current_pid_text() + "-"), std::string::npos);
  EXPECT_NE(path.find("7"), std::string::npos);
  EXPECT_NE(atomic_temp_path("latest.json", 0), atomic_temp_path("latest.json", 0));
}

TEST(PathUtilHardeningTest, ConcurrentWritesToSameTargetLeaveValidContent) {
  std::error_code ec;
  const auto dir = gda_test::test_temp_root() /
      ("path-hardening-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  ASSERT_TRUE(std::filesystem::create_directories(dir, ec)) << ec.message();
  const std::string target = (dir / "latest.json").u8string();

  constexpr int kWriters = 12;
  std::array<bool, kWriters> results{};
  std::vector<std::thread> writers;
  for (int index = 0; index < kWriters; ++index) {
    writers.emplace_back([target, index, &results]() {
      results[static_cast<std::size_t>(index)] =
          write_file_atomically(target, "writer-" + std::to_string(index));
    });
  }
  for (std::thread &writer : writers) writer.join();
  for (int index = 0; index < kWriters; ++index) {
    EXPECT_TRUE(results[static_cast<std::size_t>(index)]) << index;
  }
  std::ifstream in(std::filesystem::u8path(target), std::ios::binary);
  const std::string content((std::istreambuf_iterator<char>(in)), {});
  EXPECT_NE(content.find("writer-"), std::string::npos);
  for (const auto &entry : std::filesystem::directory_iterator(dir)) {
    EXPECT_EQ(entry.path().filename().string().find(".tmp-"), std::string::npos);
  }
  std::filesystem::remove_all(dir, ec);
}

TEST(PathUtilHardeningTest, WindowsOwnerOnlyCreatesRestrictedTempFile) {
  const std::string source = gda_test::read_source("src/core/path_util.hpp");
  EXPECT_NE(source.find("CreateFileW"), std::string::npos);
  EXPECT_NE(source.find("SECURITY_ATTRIBUTES"), std::string::npos);
  EXPECT_NE(source.find("SetEntriesInAclW"), std::string::npos);
}

TEST(PathUtilHardeningTest, NormalizePathSeparatorsGuardsWindowsOnlyRewrite) {
  const std::string source = gda_test::read_source("src/core/path_util.hpp");
  const std::size_t fn = source.find("inline std::string normalize_path_separators");
  ASSERT_NE(fn, std::string::npos);
  const std::size_t guard = source.find("#ifdef _WIN32", fn);
  const std::size_t rewrite = source.find("ch = '/'", fn);
  ASSERT_NE(rewrite, std::string::npos);
  ASSERT_NE(guard, std::string::npos);
  EXPECT_LT(guard, rewrite);
#ifndef _WIN32
  EXPECT_EQ(normalize_path_separators("/tmp/project\\name"), "/tmp/project\\name");
#else
  EXPECT_EQ(normalize_path_separators("C:\\dir\\file"), "C:/dir/file");
#endif
}
