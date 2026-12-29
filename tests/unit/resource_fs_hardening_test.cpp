#include "util/resource_fs.hpp"

#include "support/test_temp.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

namespace fs = std::filesystem;
using game_develop_autopilot::resource_fs::commit_text_write_replace;
using game_develop_autopilot::resource_fs::file_transaction_temp_path;
using game_develop_autopilot::resource_fs::resource_fs_process_token;
using game_develop_autopilot::resource_fs::TextWriteCommitIo;
using game_develop_autopilot::resource_fs::TextWriteReplaceResult;
using game_develop_autopilot::resource_fs::TextWriteStage;
using game_develop_autopilot::resource_fs::text_write_staged_is_owned;
using game_develop_autopilot::resource_fs::text_write_staged_path;

std::uint64_t current_pid() {
#ifdef _WIN32
  return static_cast<std::uint64_t>(_getpid());
#else
  return static_cast<std::uint64_t>(getpid());
#endif
}

void write_text(const fs::path &path, const std::string &text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

std::string read_text(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

TextWriteCommitIo real_io() {
  TextWriteCommitIo io;
  io.exists = [](const fs::path &p, std::error_code &ec) {
    return fs::exists(p, ec);
  };
  io.rename = [](const fs::path &from, const fs::path &to) {
    std::error_code ec;
    fs::rename(from, to, ec);
    return ec;
  };
  io.remove = [](const fs::path &p) {
    std::error_code ec;
    fs::remove(p, ec);
    return ec;
  };
  return io;
}

} // namespace

TEST(ResourceFsHardeningTest, StagedWriteOwnershipSkipsPreexistingFile) {
  TextWriteReplaceResult preexisting;
  preexisting.stage = TextWriteStage::kOpen;
  preexisting.error = godot::ERR_FILE_ALREADY_IN_USE;
  EXPECT_FALSE(text_write_staged_is_owned(preexisting));

  TextWriteReplaceResult failed_open;
  failed_open.stage = TextWriteStage::kOpen;
  failed_open.error = godot::ERR_FILE_CANT_OPEN;
  EXPECT_TRUE(text_write_staged_is_owned(failed_open));

  TextWriteReplaceResult failed_store;
  failed_store.stage = TextWriteStage::kStore;
  failed_store.error = godot::ERR_FILE_CANT_WRITE;
  EXPECT_TRUE(text_write_staged_is_owned(failed_store));
}

TEST(ResourceFsHardeningTest, TempPathsCarryProcessIdentityAndEntropy) {
  const std::string pid = std::to_string(current_pid());
  EXPECT_NE(resource_fs_process_token().find(pid), std::string::npos);
  const std::string staged = text_write_staged_path("res://a.tres");
  EXPECT_NE(staged.find(pid), std::string::npos);
  EXPECT_NE(text_write_staged_path("res://a.tres"), staged);
  const std::string txn = file_transaction_temp_path("res://a.tres", 1, 0);
  EXPECT_NE(txn.find(pid), std::string::npos);
  EXPECT_NE(file_transaction_temp_path("res://a.tres", 1, 0), txn);
}

TEST(ResourceFsHardeningTest, RollbackFailureIsReportedAndBackupRetained) {
  const auto dir = gda_test::test_temp_root() /
      ("gda-resource-rollback-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::error_code ec;
  ASSERT_TRUE(fs::create_directories(dir, ec)) << ec.message();
  const fs::path target = dir / "target.txt";
  const fs::path staged = dir / "staged.txt";
  const fs::path backup = dir / "backup.txt";
  write_text(target, "ORIGINAL");
  write_text(staged, "NEW");

  TextWriteCommitIo io = real_io();
  int rename_calls = 0;
  io.rename = [&](const fs::path &from, const fs::path &to) {
    ++rename_calls;
    if (rename_calls == 1 || rename_calls == 3 || rename_calls == 4) {
      return std::make_error_code(std::errc::permission_denied);
    }
    std::error_code local;
    fs::rename(from, to, local);
    return local;
  };

  const auto result = commit_text_write_replace("res://target.txt", staged,
                                                target, backup, io);
  EXPECT_FALSE(result.ok);
  EXPECT_TRUE(result.rollback_failed);
  EXPECT_EQ(result.backup_path, backup.u8string());
  EXPECT_NE(result.message.find("rollback failed"), std::string::npos);
  EXPECT_TRUE(fs::exists(backup, ec));
  fs::remove_all(dir, ec);
}

TEST(ResourceFsHardeningTest, BackupCleanupFailureIsReported) {
  const auto dir = gda_test::test_temp_root() /
      ("gda-resource-backup-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::error_code ec;
  ASSERT_TRUE(fs::create_directories(dir, ec)) << ec.message();
  const fs::path target = dir / "target.txt";
  const fs::path staged = dir / "staged.txt";
  const fs::path backup = dir / "backup.txt";
  write_text(target, "ORIGINAL");
  write_text(staged, "NEW");

  TextWriteCommitIo io = real_io();
  bool first_rename = true;
  io.rename = [&](const fs::path &from, const fs::path &to) {
    if (first_rename) {
      first_rename = false;
      return std::make_error_code(std::errc::permission_denied);
    }
    std::error_code local;
    fs::rename(from, to, local);
    return local;
  };
  io.remove = [](const fs::path &) {
    return std::make_error_code(std::errc::permission_denied);
  };

  const auto result = commit_text_write_replace("res://target.txt", staged,
                                                target, backup, io);
  EXPECT_TRUE(result.ok);
  EXPECT_TRUE(result.backup_cleanup_failed);
  EXPECT_EQ(result.backup_path, backup.u8string());
  EXPECT_TRUE(fs::exists(backup, ec));
  EXPECT_EQ(read_text(target), "NEW");
  fs::remove_all(dir, ec);
}
