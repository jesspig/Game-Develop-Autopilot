#ifndef GDA_LOG_ROTATION_HPP
#define GDA_LOG_ROTATION_HPP

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/path_util.hpp"

namespace game_develop_autopilot {
namespace log_rotation {

constexpr int kMaxFiles = 24;
constexpr std::int64_t kMaxBytes = 2LL * 1024LL * 1024LL * 1024LL;

namespace detail {

inline std::uint64_t directory_bytes(const std::filesystem::path& path, std::error_code& ec) {
  std::uint64_t total = 0;
  std::filesystem::recursive_directory_iterator it(
      path, std::filesystem::directory_options::skip_permission_denied, ec);
  if (ec) return 0;
  for (; it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) break;
    std::error_code entry_ec;
    if (it->is_regular_file(entry_ec) && !entry_ec) {
      const auto size = it->file_size(entry_ec);
      if (!entry_ec) total += static_cast<std::uint64_t>(size);
    }
  }
  return total;
}

inline std::uint64_t modified_ms(const std::filesystem::path& path, std::error_code& ec) {
  const auto stamp = std::filesystem::last_write_time(path, ec);
  if (ec) return 0;
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(stamp.time_since_epoch()).count());
}

struct Entry {
  std::string name;
  std::filesystem::path path;
  std::uint64_t modified = 0;
  std::uint64_t bytes = 0;
};

}  // namespace detail

inline void prune_segments(const std::string& segments_root, const std::string& active_dir,
                           int max_files = kMaxFiles, std::int64_t max_bytes = kMaxBytes) {
  std::error_code ec;
  const std::filesystem::path root = to_fs_path(segments_root);
  if (!std::filesystem::is_directory(root, ec) || ec) return;
  const std::string active_name = active_dir.empty() ? std::string() : path_basename(active_dir);
  std::vector<detail::Entry> entries;
  std::filesystem::directory_iterator it(
      root, std::filesystem::directory_options::skip_permission_denied, ec);
  if (ec) return;
  for (; it != std::filesystem::directory_iterator(); it.increment(ec)) {
    if (ec) break;
    std::error_code entry_ec;
    if (!it->is_directory(entry_ec) || entry_ec) continue;
    const std::string name = it->path().filename().u8string();
    if (!active_name.empty() && name == active_name) continue;
    detail::Entry entry;
    entry.name = name;
    entry.path = it->path();
    entry.modified = detail::modified_ms(entry.path, entry_ec);
    if (entry_ec) continue;
    entry_ec.clear();
    entry.bytes = detail::directory_bytes(entry.path, entry_ec);
    if (entry_ec) continue;
    entries.push_back(std::move(entry));
  }
  std::sort(entries.begin(), entries.end(), [](const detail::Entry& a, const detail::Entry& b) {
    if (a.modified != b.modified) return a.modified < b.modified;
    return a.name < b.name;
  });
  std::int64_t total = 0;
  if (!active_dir.empty()) {
    std::error_code active_ec;
    total += static_cast<std::int64_t>(
        detail::directory_bytes(to_fs_path(active_dir), active_ec));
  }
  for (const auto& entry : entries) total += static_cast<std::int64_t>(entry.bytes);
  const int file_limit = max_files > 1 ? max_files - 1 : 0;
  std::size_t count = entries.size();
  for (const auto& entry : entries) {
    if (static_cast<int>(count) <= file_limit && (max_bytes < 0 || total <= max_bytes)) break;
    std::error_code remove_ec;
    std::filesystem::remove_all(entry.path, remove_ec);
    if (!remove_ec) {
      total -= static_cast<std::int64_t>(entry.bytes);
      --count;
    }
  }
}

}  // namespace log_rotation
}  // namespace game_develop_autopilot

#endif
