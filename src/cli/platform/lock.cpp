#include "platform/lock.hpp"

#include "platform/platform.hpp"
#include "platform/process.hpp"

#include <atomic>
#include <cstdlib>
#include <string>

namespace gda {
namespace cli {
namespace platform {
namespace {

constexpr std::int64_t kStealRetryWindowMillis = 250;
constexpr std::int64_t kClaimStaleMillis = 10000;
constexpr std::int64_t kClockSkewToleranceMillis = 1000;
constexpr int kTransientFailureRetries = 3;
std::atomic<std::uint64_t> g_release_token{0};

bool parse_lock_owner(std::string_view text, std::int64_t& pid) {
  std::string digits;
  for (const char ch : text) {
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
    if (ch < '0' || ch > '9') return false;
    digits.push_back(ch);
  }
  if (digits.empty() || digits.size() > 18) return false;
  const std::int64_t parsed = std::strtoll(digits.c_str(), nullptr, 10);
  if (parsed <= 0 || parsed > kMaxProcessId) return false;
  pid = parsed;
  return true;
}

bool is_stale_owner(std::string_view path, std::int64_t stale_millis,
                    std::int64_t& modified, std::string& content,
                    std::string& error) {
  if (!fs_file_mtime_millis(path, modified)) return false;
  if (!fs_read_file(path, content, error)) return false;
  std::int64_t holder = 0;
  if (!parse_lock_owner(content, holder)) return false;
  std::int64_t owner_start = 0;
  if (process_start_time_millis(holder, owner_start) &&
      owner_start > modified + kClockSkewToleranceMillis) {
    return true;
  }
  const std::int64_t age = clock_now_millis() - modified;
  if (age >= 0 && age < stale_millis) return false;
  return !process_is_alive(holder);
}

bool claim_steal(std::string_view path, std::string& error) {
  const std::string claim = std::string(path) + ".steal";
  std::int64_t modified = 0;
  if (fs_file_mtime_millis(claim, modified) &&
      clock_now_millis() - modified >= kClaimStaleMillis) {
    fs_remove_file(claim, error);
  }
  return fs_create_exclusive(claim, std::to_string(process_current_pid()), error) ==
         FileCreateResult::Created;
}

bool steal_stale_lock(std::string_view path, std::int64_t stale_millis,
                      const std::string& owner) {
  std::string error;
  std::int64_t modified = 0;
  std::string content;
  if (!is_stale_owner(path, stale_millis, modified, content, error)) return false;
  if (!claim_steal(path, error)) return false;
  std::int64_t verified_modified = 0;
  std::string verified_content;
  const bool still_stale =
      is_stale_owner(path, stale_millis, verified_modified, verified_content, error) &&
      verified_modified == modified && verified_content == content;
  if (still_stale && fs_remove_file(path, error)) {
    for (int attempt = 0; attempt < 8; ++attempt) {
      const FileCreateResult created = fs_create_exclusive(path, owner, error);
      if (created == FileCreateResult::Created) {
        fs_remove_file(std::string(path) + ".steal", error);
        return true;
      }
      if (created == FileCreateResult::Exists) break;
      sleep_millis(kLockRetryIntervalMillis);
    }
  }
  fs_remove_file(std::string(path) + ".steal", error);
  return false;
}

}  // namespace

LockAttempt lock_acquire(std::string_view path, std::int64_t timeout_millis, std::int64_t stale_millis) {
  LockAttempt attempt;
  std::string error;
  if (!fs_make_directories(path_parent(path), error)) {
    attempt.outcome = LockOutcome::Failed;
    attempt.error = error;
    return attempt;
  }
  const std::string owner = std::to_string(process_current_pid());
  const std::int64_t start = clock_monotonic_millis();
  const std::int64_t deadline = start + timeout_millis;
  const std::int64_t steal_deadline = deadline + kStealRetryWindowMillis;
  int transient_failures = 0;
  for (;;) {
    const FileCreateResult created = fs_create_exclusive(path, owner, error);
    if (created == FileCreateResult::Created) {
      attempt.outcome = LockOutcome::Acquired;
      return attempt;
    }
    if (created == FileCreateResult::Failed) {
      if (transient_failures < kTransientFailureRetries) {
        ++transient_failures;
        sleep_millis(kLockRetryIntervalMillis);
        continue;
      }
      attempt.outcome = LockOutcome::Failed;
      attempt.error = error;
      return attempt;
    }
    transient_failures = 0;
    const std::int64_t now = clock_monotonic_millis();
    if (now >= deadline) {
      if (now < steal_deadline) {
        if (steal_stale_lock(path, stale_millis, owner)) {
          attempt.outcome = LockOutcome::Acquired;
          return attempt;
        }
      } else {
        attempt.outcome = LockOutcome::Busy;
        return attempt;
      }
    }
    sleep_millis(kLockRetryIntervalMillis);
  }
}

void lock_release(std::string_view path) {
  std::string content;
  std::string error;
  if (!fs_read_file(path, content, error)) {
    return;
  }
  std::int64_t holder = 0;
  if (!parse_lock_owner(content, holder) ||
      holder != process_current_pid()) {
    return;
  }
  const std::string claimed = std::string(path) + ".release." + std::to_string(process_current_pid()) + "." +
                              std::to_string(g_release_token.fetch_add(1, std::memory_order_relaxed));
  if (!fs_rename(path, claimed, error)) {
    return;
  }
  std::string verified;
  if (fs_read_file(claimed, verified, error) && parse_lock_owner(verified, holder) &&
      holder == process_current_pid()) {
    fs_remove_file(claimed, error);
    return;
  }
  if (!fs_exists(path)) {
    if (fs_rename(claimed, path, error)) return;
  }
  fs_remove_file(claimed, error);
}

}  // namespace platform
}  // namespace cli
}  // namespace gda
