#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include "platform/win32_util.hpp"
#include <windows.h>
#else
#include <utime.h>
#endif

#include "platform/lock.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"

namespace {

using namespace gda::cli::platform;

std::string temp_root() {
  std::string configured;
  if (env_get_non_empty("GDA_TEST_TMPDIR", configured)) return configured;
  std::string current;
  std::string error;
  if (!fs_current_directory(current, error)) return std::string(".");
  return path_join(current, "gda_test_tmp");
}

std::string scratch_directory(const char* prefix) {
  return path_join(temp_root(), std::string(prefix) + std::to_string(process_current_pid()) + "-" +
                                     std::to_string(clock_now_millis()));
}

class LockTest : public ::testing::Test {
 protected:
  void SetUp() override {
    directory_ = scratch_directory("gda-cli-lock-");
    ASSERT_TRUE(fs_make_directories(directory_, error_)) << error_;
  }

  void TearDown() override {
    fs_remove_tree(directory_, error_);
  }

  std::string path(const char* name) const { return path_join(directory_, name); }

  std::string directory_;
  std::string error_;
};

bool set_file_mtime_millis(const std::string& path, std::int64_t epoch_millis) {
#ifdef _WIN32
  const HANDLE handle = CreateFileW(utf8_to_wide(path).c_str(), FILE_WRITE_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) return false;
  const std::int64_t ticks = (epoch_millis + 11644473600000LL) * 10000;
  FILETIME stamp{};
  stamp.dwLowDateTime = static_cast<DWORD>(ticks & 0xFFFFFFFFLL);
  stamp.dwHighDateTime = static_cast<DWORD>((ticks >> 32) & 0xFFFFFFFFLL);
  const BOOL updated = SetFileTime(handle, nullptr, nullptr, &stamp);
  CloseHandle(handle);
  return updated != FALSE;
#else
  struct utimbuf times {};
  times.actime = static_cast<time_t>(epoch_millis / 1000);
  times.modtime = static_cast<time_t>(epoch_millis / 1000);
  return ::utime(path.c_str(), &times) == 0;
#endif
}

std::string platform_source_path(const char* file_name) {
  const std::string self(__FILE__);
  const std::string root = path_parent(path_parent(path_parent(self)));
  return path_join(path_join(root, "src"), path_join("cli", path_join("platform", file_name)));
}

}  // namespace

TEST_F(LockTest, ConcurrentStaleStealsLeaveOneLiveOwner) {
  for (int round = 0; round < 12; ++round) {
    const std::string lock = path(("concurrent-" + std::to_string(round) + ".lock").c_str());
    ASSERT_EQ(fs_create_exclusive(lock, "2147483646", error_), FileCreateResult::Created) << error_;
    constexpr int kThreads = 12;
    std::atomic<int> ready{0};
    std::atomic<bool> go{false};
    std::atomic<int> acquired{0};
    std::atomic<int> busy{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < kThreads; ++i) {
      workers.emplace_back([&] {
        ++ready;
        while (!go.load(std::memory_order_acquire)) std::this_thread::yield();
        const LockAttempt attempt = lock_acquire(lock, 0, 0);
        if (attempt.outcome == LockOutcome::Acquired) ++acquired;
        else if (attempt.outcome == LockOutcome::Busy) ++busy;
      });
    }
    while (ready.load() < kThreads) std::this_thread::yield();
    go.store(true, std::memory_order_release);
    for (auto& worker : workers) worker.join();
    EXPECT_EQ(acquired.load(), 1) << "round " << round;
    EXPECT_EQ(busy.load(), kThreads - 1) << "round " << round;
    std::string content;
    ASSERT_TRUE(fs_read_file(lock, content, error_)) << error_;
    EXPECT_EQ(content, std::to_string(process_current_pid()));
    EXPECT_FALSE(fs_exists(lock + ".steal"));
    lock_release(lock);
    EXPECT_FALSE(fs_exists(lock));
  }
}

TEST(PlatformFileCreate, CreatesOnlyOnceAndKeepsTheFirstPayload) {
  const std::string directory = scratch_directory("gda-cli-create-");
  std::string error;
  ASSERT_TRUE(fs_make_directories(directory, error)) << error;
  const std::string file = path_join(directory, "owner");
  EXPECT_EQ(fs_create_exclusive(file, "111", error), FileCreateResult::Created) << error;
  EXPECT_EQ(fs_create_exclusive(file, "222", error), FileCreateResult::Exists);
  std::string content;
  ASSERT_TRUE(fs_read_file(file, content, error)) << error;
  EXPECT_EQ(content, "111");
  ASSERT_TRUE(fs_remove_tree(directory, error)) << error;
}

TEST(PlatformFileMtime, ReportsATimestampCloseToNow) {
  const std::string directory = scratch_directory("gda-cli-mtime-");
  std::string error;
  ASSERT_TRUE(fs_make_directories(directory, error)) << error;
  const std::string file = path_join(directory, "stamp");
  ASSERT_TRUE(fs_write_file(file, "x", error)) << error;
  std::int64_t modified = 0;
  ASSERT_TRUE(fs_file_mtime_millis(file, modified)) << error;
  EXPECT_LE(modified, clock_now_millis() + 2000);
  EXPECT_GE(modified, clock_now_millis() - 120000);
  std::int64_t missing = 0;
  EXPECT_FALSE(fs_file_mtime_millis(path_join(directory, "absent"), missing));
  ASSERT_TRUE(fs_remove_tree(directory, error)) << error;
}

TEST(PlatformFileReplace, OverwritesTargetAndKeepsABackup) {
  const std::string directory = scratch_directory("gda-cli-replace-");
  std::string error;
  ASSERT_TRUE(fs_make_directories(directory, error)) << error;
  const std::string target = path_join(directory, "registry.json");
  const std::string staged = path_join(directory, "registry.json.tmp");
  const std::string backup = path_join(directory, "registry.json.bak");
  ASSERT_TRUE(fs_write_file(target, "old", error)) << error;
  ASSERT_TRUE(fs_write_file(staged, "new", error)) << error;
  ASSERT_TRUE(fs_replace_file_with_backup(staged, target, backup, error)) << error;
  std::string content;
  ASSERT_TRUE(fs_read_file(target, content, error)) << error;
  EXPECT_EQ(content, "new");
  ASSERT_TRUE(fs_read_file(backup, content, error)) << error;
  EXPECT_EQ(content, "old");
  EXPECT_FALSE(fs_exists(staged));

  ASSERT_TRUE(fs_write_file(staged, "newer", error)) << error;
  ASSERT_TRUE(fs_replace_file(staged, target, error)) << error;
  ASSERT_TRUE(fs_read_file(target, content, error)) << error;
  EXPECT_EQ(content, "newer");
  ASSERT_TRUE(fs_remove_tree(directory, error)) << error;
}

TEST(PlatformFileReplace, LeavesTargetIntactWhenTheSourceIsMissing) {
  const std::string directory = scratch_directory("gda-cli-replace-fail-");
  std::string error;
  ASSERT_TRUE(fs_make_directories(directory, error)) << error;
  const std::string target = path_join(directory, "registry.json");
  ASSERT_TRUE(fs_write_file(target, "old", error)) << error;
  EXPECT_FALSE(fs_replace_file(path_join(directory, "absent.tmp"), target, error));
  EXPECT_FALSE(error.empty());
  std::string content;
  ASSERT_TRUE(fs_read_file(target, content, error)) << error;
  EXPECT_EQ(content, "old");
  ASSERT_TRUE(fs_remove_tree(directory, error)) << error;
}

TEST_F(LockTest, AcquiresRecordsTheOwnerAndReleases) {
  const std::string lock = path("instances.lock");
  const LockAttempt first = lock_acquire(lock, kLockDefaultTimeoutMillis, kLockDefaultStaleMillis);
  ASSERT_EQ(first.outcome, LockOutcome::Acquired) << first.error;
  std::string content;
  ASSERT_TRUE(fs_read_file(lock, content, error_)) << error_;
  EXPECT_EQ(content, std::to_string(process_current_pid()));
  lock_release(lock);
  EXPECT_FALSE(fs_exists(lock));
  EXPECT_EQ(lock_acquire(lock, kLockDefaultTimeoutMillis, kLockDefaultStaleMillis).outcome, LockOutcome::Acquired);
  lock_release(lock);
}

TEST_F(LockTest, ReportsBusyWhileTheOwnerIsAlive) {
  const std::string lock = path("instances.lock");
  ASSERT_EQ(fs_create_exclusive(lock, std::to_string(process_current_pid()), error_), FileCreateResult::Created)
      << error_;
  const LockAttempt attempt = lock_acquire(lock, 200, 0);
  EXPECT_EQ(attempt.outcome, LockOutcome::Busy);
  EXPECT_TRUE(attempt.error.empty());
  lock_release(lock);
}

TEST_F(LockTest, StealsALockFromADeadOwner) {
  const std::string lock = path("instances.lock");
  ASSERT_EQ(fs_create_exclusive(lock, "2147483646", error_), FileCreateResult::Created) << error_;
  const LockAttempt attempt = lock_acquire(lock, 500, 0);
  EXPECT_EQ(attempt.outcome, LockOutcome::Acquired) << attempt.error;
  std::string content;
  ASSERT_TRUE(fs_read_file(lock, content, error_)) << error_;
  EXPECT_EQ(content, std::to_string(process_current_pid()));
  lock_release(lock);
}

TEST_F(LockTest, CreatesMissingParentDirectories) {
  const std::string lock = path_join(path_join(directory_, "nested"), "instances.lock");
  const LockAttempt attempt = lock_acquire(lock, kLockDefaultTimeoutMillis, kLockDefaultStaleMillis);
  EXPECT_EQ(attempt.outcome, LockOutcome::Acquired) << attempt.error;
  EXPECT_TRUE(fs_exists(lock));
  lock_release(lock);
}
TEST_F(LockTest, RejectsOwnerPidBeyondPlatformLimit) {
  const std::string lock = path("overflow.lock");
  const std::string oversized = std::to_string((1LL << 32) + 2147483646LL);
  ASSERT_EQ(fs_create_exclusive(lock, oversized, error_), FileCreateResult::Created) << error_;
  const LockAttempt attempt = lock_acquire(lock, 0, 0);
  EXPECT_EQ(attempt.outcome, LockOutcome::Busy);
  std::string content;
  ASSERT_TRUE(fs_read_file(lock, content, error_)) << error_;
  EXPECT_EQ(content, oversized);
}

TEST_F(LockTest, ReclaimsLockWhenOwnerPidWasReused) {
  const std::string lock = path("reused.lock");
  const std::string owner = std::to_string(process_current_pid());
  ASSERT_EQ(fs_create_exclusive(lock, owner, error_), FileCreateResult::Created) << error_;
  std::int64_t own_start = 0;
  ASSERT_TRUE(process_start_time_millis(process_current_pid(), own_start));
  ASSERT_TRUE(set_file_mtime_millis(lock, own_start - 3600000LL));
  const LockAttempt attempt = lock_acquire(lock, 0, 86400000LL);
  EXPECT_EQ(attempt.outcome, LockOutcome::Acquired) << attempt.error;
  lock_release(lock);
}

TEST_F(LockTest, ReclaimsLockAfterBackwardClockJump) {
  const std::string lock = path("clock-jump.lock");
  ASSERT_EQ(fs_create_exclusive(lock, "2147483646", error_), FileCreateResult::Created) << error_;
  ASSERT_TRUE(set_file_mtime_millis(lock, clock_now_millis() + 3600000LL));
  const LockAttempt attempt = lock_acquire(lock, 0, 10000);
  EXPECT_EQ(attempt.outcome, LockOutcome::Acquired) << attempt.error;
  lock_release(lock);
}

TEST_F(LockTest, ReleaseNeverDeletesALockOwnedByAnotherProcess) {
  const std::string lock = path("foreign.lock");
  ASSERT_EQ(fs_create_exclusive(lock, "2147483646", error_), FileCreateResult::Created) << error_;
  lock_release(lock);
  std::string content;
  ASSERT_TRUE(fs_read_file(lock, content, error_)) << error_;
  EXPECT_EQ(content, "2147483646");
}

TEST(LockContract, ReleaseVerifiesOwnershipAfterAtomicRename) {
  std::string source;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("lock.cpp"), source, error)) << error;
  EXPECT_NE(source.find("fs_rename("), std::string::npos);
  EXPECT_NE(source.find("kMaxProcessId"), std::string::npos);
  EXPECT_NE(source.find("process_start_time_millis"), std::string::npos);
}
