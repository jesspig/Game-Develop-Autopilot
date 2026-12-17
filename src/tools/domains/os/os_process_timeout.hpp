#ifndef GDA_OS_PROCESS_TIMEOUT_HPP
#define GDA_OS_PROCESS_TIMEOUT_HPP

#include <string>

namespace game_develop_autopilot {
namespace os_ops_detail {

inline std::string termination_detail(bool termination_confirmed) {
  return termination_confirmed
      ? "it was terminated and the call is cancelled (not retryable)"
      : "termination was not confirmed; the process may still be running "
        "(not retryable - inspect the process before acting again)";
}

} // namespace os_ops_detail
} // namespace game_develop_autopilot

#endif
