#ifndef GDA_RUNTIME_ERROR_CURSOR_HPP
#define GDA_RUNTIME_ERROR_CURSOR_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace game_develop_autopilot {
namespace runtime {
namespace error_cursor {

inline bool error_seq_after(int64_t seq, int64_t since) {
  return seq > since;
}

inline int64_t next_error_seq(int64_t max_returned, int64_t current) {
  return max_returned > 0 ? max_returned : current;
}

inline bool grouped_page_uses_window(int64_t group_limit,
                                     std::size_t total_groups) {
  return group_limit >= 0 &&
         static_cast<std::size_t>(group_limit) < total_groups;
}

inline std::size_t grouped_window_size(int64_t group_limit,
                                       std::size_t total_errors) {
  if (group_limit < 0)
    return total_errors;
  const auto limit = static_cast<std::size_t>(group_limit);
  return limit < total_errors ? limit : total_errors;
}

inline int64_t grouped_next_seq(int64_t, std::size_t, bool, int64_t,
                                int64_t max_returned, int64_t current) {
  return next_error_seq(max_returned, current);
}

struct GroupedErrorItem {
  int64_t seq = 0;
  std::string key;
  std::string file;
  std::string func;
  int64_t line = 0;
  std::string error;
  std::string descr;
  bool is_warning = false;
  int hr = 0;
  int min = 0;
  int sec = 0;
  int msec = 0;
  std::vector<std::string> stack;
};

struct GroupedErrorGroup {
  std::size_t count = 0;
  std::size_t first_index = 0;
  std::size_t last_index = 0;
  std::size_t sample_index = 0;
  int64_t last_seq = 0;
};

struct GroupedErrorPage {
  std::vector<GroupedErrorGroup> groups;
  int64_t next_seq = 0;
  std::size_t total_errors = 0;
  std::size_t total_groups = 0;
};

inline std::size_t grouped_window_end(const std::vector<GroupedErrorItem> &items,
                                      std::size_t initial) {
  std::unordered_map<std::string, std::size_t> last_by_key;
  for (std::size_t i = 0; i < items.size(); ++i)
    last_by_key[items[i].key] = i;
  std::size_t end = initial;
  for (std::size_t i = 0; i < end; ++i) {
    auto it = last_by_key.find(items[i].key);
    if (it != last_by_key.end() && it->second >= end)
      end = it->second + 1;
  }
  return end;
}

inline std::vector<GroupedErrorGroup> build_error_groups(
    const std::vector<GroupedErrorItem> &items) {
  std::unordered_map<std::string, std::size_t> index_by_key;
  std::vector<GroupedErrorGroup> groups;
  for (std::size_t i = 0; i < items.size(); ++i) {
    auto it = index_by_key.find(items[i].key);
    if (it == index_by_key.end()) {
      index_by_key.emplace(items[i].key, groups.size());
      GroupedErrorGroup group;
      group.count = 1;
      group.first_index = i;
      group.last_index = i;
      group.sample_index = i;
      group.last_seq = items[i].seq;
      groups.push_back(group);
    } else {
      GroupedErrorGroup &group = groups[it->second];
      ++group.count;
      group.last_index = i;
      group.last_seq = items[i].seq;
    }
  }
  return groups;
}

inline GroupedErrorPage page_grouped_errors(
    const std::vector<GroupedErrorItem> &items, int64_t group_limit,
    int64_t current) {
  GroupedErrorPage page;
  page.total_errors = items.size();
  const auto all = build_error_groups(items);
  page.total_groups = all.size();
  const bool windowed = grouped_page_uses_window(group_limit, all.size());
  const std::size_t used =
      windowed
          ? grouped_window_end(
                items, grouped_window_size(group_limit, items.size()))
          : items.size();
  const auto source =
      windowed
          ? std::vector<GroupedErrorItem>(
                items.begin(),
                items.begin() + static_cast<std::ptrdiff_t>(used))
          : items;
  const auto groups = windowed ? build_error_groups(source) : all;
  std::vector<std::size_t> order(groups.size());
  for (std::size_t i = 0; i < order.size(); ++i)
    order[i] = i;
  std::stable_sort(order.begin(), order.end(),
                   [&](std::size_t a, std::size_t b) {
                     return groups[a].count > groups[b].count;
                   });
  int64_t max_returned = 0;
  for (std::size_t index : order) {
    page.groups.push_back(groups[index]);
    if (groups[index].last_seq > max_returned)
      max_returned = groups[index].last_seq;
  }
  page.next_seq = grouped_next_seq(group_limit, all.size(), false, 0,
                                   max_returned, current);
  return page;
}

} // namespace error_cursor
} // namespace runtime
} // namespace game_develop_autopilot

#endif
