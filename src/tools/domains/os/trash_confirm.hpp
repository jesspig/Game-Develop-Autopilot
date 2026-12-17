#ifndef GDA_TRASH_CONFIRM_HPP
#define GDA_TRASH_CONFIRM_HPP

#include <string>

namespace game_develop_autopilot {
namespace os_ops_detail {

inline bool trash_needs_confirm(const std::string &action, bool confirm_provided) {
  return action == "trash" && !confirm_provided;
}

} // namespace os_ops_detail
} // namespace game_develop_autopilot

#endif
