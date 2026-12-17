#ifndef GDA_ERROR_UTIL_HPP
#define GDA_ERROR_UTIL_HPP

#include <godot_cpp/variant/string.hpp>
#include "util/json_value.hpp"
#include <cstdint>
#include <string>
#include <utility>

namespace game_develop_autopilot {
namespace util {

game_develop_autopilot::util::JsonValue error_json(const std::string &msg);

game_develop_autopilot::util::JsonValue engine_error_json(int64_t engine_error_code,
                                                  const std::string &operation);

game_develop_autopilot::util::JsonValue ok_result(game_develop_autopilot::util::JsonValue value);

const game_develop_autopilot::util::JsonValue *find_result_or_data(const game_develop_autopilot::util::JsonValue &body);

game_develop_autopilot::util::JsonValue *find_result_or_data(game_develop_autopilot::util::JsonValue &body);

std::string to_std(const godot::String &s);

game_develop_autopilot::util::JsonValue error_detail(const std::string &fact,
                            const std::string &position,
                            const std::string &expected,
                            const std::string &action);

} // namespace util
} // namespace game_develop_autopilot

#endif
