#ifndef GDA_BATCH_VERDICT_HPP
#define GDA_BATCH_VERDICT_HPP

#include "tools/base/tool_spec.hpp"

#include "util/json_value.hpp"

#include <cstdint>
#include <string>

namespace game_develop_autopilot {
namespace batch_detail {

inline bool op_succeeded(const game_develop_autopilot::util::JsonValue &result) {
  return spec_detail::verdict_of(result).ok;
}

inline void stamp_rollback_skipped(game_develop_autopilot::util::JsonValue &response,
                                   const std::string &reason) {
  response["rolled_back"] = game_develop_autopilot::util::JsonValue(int64_t{0});
  if (!reason.empty())
    response["rollback_skipped_reason"] =
        game_develop_autopilot::util::JsonValue(reason);
}

} // namespace batch_detail
} // namespace game_develop_autopilot

#endif
