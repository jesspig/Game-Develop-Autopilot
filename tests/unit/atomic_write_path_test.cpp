#include "core/path_util.hpp"
#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using game_develop_autopilot::atomic_temp_path;
using game_develop_autopilot::write_file_atomically;

TEST(AtomicWritePathTest, TempPathIncludesSerialAndIsUnique) {
  const std::string a = atomic_temp_path("state.json", 11);
  const std::string b = atomic_temp_path("state.json", 12);
  EXPECT_NE(a, b);
  EXPECT_NE(a.find(".tmp-"), std::string::npos);
  EXPECT_NE(a.find("11"), std::string::npos);
}

TEST(AtomicWritePathTest, AutoSerialTempPathsDiffer) {
  EXPECT_NE(atomic_temp_path("state.json", 0), atomic_temp_path("state.json", 0));
}

TEST(AtomicWritePathTest, WriteReplacesContentWithoutTempResidue) {
  std::error_code ec;
  const auto dir = gda_test::test_temp_root() /
      ("atomic-path-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  ASSERT_TRUE(std::filesystem::create_directory(dir, ec)) << ec.message();
  const std::filesystem::path target = dir / "index.json";
  { std::ofstream(target, std::ios::binary) << "OLD"; }
  EXPECT_TRUE(write_file_atomically(target.string(), "NEW"));
  std::ifstream in(target, std::ios::binary);
  const std::string content((std::istreambuf_iterator<char>(in)), {});
  EXPECT_EQ(content, "NEW");
  in.close();
  for (const auto &entry : std::filesystem::directory_iterator(dir)) {
    EXPECT_EQ(entry.path().filename().string().find(".tmp-"), std::string::npos);
  }
  std::filesystem::remove_all(dir, ec);
}

TEST(AtomicWritePathTest, WritesUnicodeProjectPaths) {
  std::error_code ec;
  const auto dir = gda_test::test_temp_root() /
      ("atomic-unicode-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())) /
      std::filesystem::u8path("\xe6\xb5\x8b\xe8\xaf\x95 \xe9\xa1\xb9\xe7\x9b\xae");
  ASSERT_TRUE(std::filesystem::create_directories(dir, ec)) << ec.message();
  const std::filesystem::path target = dir / "index.json";
  const std::string path = target.u8string();
  ASSERT_TRUE(write_file_atomically(path, "unicode")) << path;
  std::ifstream input(target, std::ios::binary);
  ASSERT_TRUE(input.is_open()) << path;
  const std::string content((std::istreambuf_iterator<char>(input)), {});
  EXPECT_EQ(content, "unicode");
  std::filesystem::remove_all(dir.parent_path(), ec);
}

TEST(AtomicWritePathTest, ConcurrentWritesLeaveValidFilesAndNoTempResidue) {
  std::error_code ec;
  const auto dir = gda_test::test_temp_root() /
      ("atomic-concurrent-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  ASSERT_TRUE(std::filesystem::create_directory(dir, ec)) << ec.message();

  constexpr int kWriters = 8;
  std::array<bool, kWriters> results{};
  std::vector<std::thread> writers;
  for (int index = 0; index < kWriters; ++index) {
    writers.emplace_back([dir, index, &results]() {
      const std::string name = "record-" + std::to_string(index) + ".json";
      results[static_cast<std::size_t>(index)] =
          write_file_atomically((dir / name).u8string(), std::string("{\"id\":") +
                                std::to_string(index) + "}");
    });
  }
  for (std::thread &writer : writers) writer.join();
  for (int index = 0; index < kWriters; ++index) {
    EXPECT_TRUE(results[index]) << index;
    std::ifstream input(dir / ("record-" + std::to_string(index) + ".json"));
    ASSERT_TRUE(input.is_open()) << index;
    const std::string content((std::istreambuf_iterator<char>(input)), {});
    EXPECT_EQ(content, std::string("{\"id\":") + std::to_string(index) + "}");
  }

  int files = 0;
  for (const auto &entry : std::filesystem::directory_iterator(dir)) {
    EXPECT_EQ(entry.path().extension().string(), ".json");
    ++files;
  }
  EXPECT_EQ(files, kWriters);
  std::filesystem::remove_all(dir, ec);
}