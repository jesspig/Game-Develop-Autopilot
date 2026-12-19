#ifndef GDA_RUNTIME_ERROR_CURSOR_HPP
#define GDA_RUNTIME_ERROR_CURSOR_HPP

#include <cstddef>
#include <cstdint>

namespace game_develop_autopilot {
namespace runtime {
namespace error_cursor {

inline bool error_seq_after(int64_t seq, int64_t since) {
  return seq > since;
}

inline int64_t next_error_seq(int64_t max_returned, int64_t current) {
  return max_returned > 0 ? max_returned : current;
}

inline int64_t grouped_next_seq(int64_t group_limit, std::size_t total_groups,
                                bool has_since_seq, int64_t since_seq,
                                int64_t max_returned, int64_t current) {
  if (group_limit >= 0 && static_cast<std::size_t>(group_limit) < total_groups) {
    return has_since_seq ? since_seq : 0;
  }
  return next_error_seq(max_returned, current);
}

} // namespace error_cursor
} // namespace runtime
} // namespace game_develop_autopilot

#endif
