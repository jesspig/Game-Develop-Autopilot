#ifndef GDA_LOG_OPS_HPP
#define GDA_LOG_OPS_HPP

#include "util/json_value.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace game_develop_autopilot {
namespace log_ops {

std::vector<std::string> filter_log_lines(const std::vector<std::string> &lines,
                                          const std::string &filter,
                                          int64_t limit);

game_develop_autopilot::util::JsonValue handle_log_get_game_entries(const game_develop_autopilot::util::JsonValue &args);

}
} // namespace game_develop_autopilot

#endif
