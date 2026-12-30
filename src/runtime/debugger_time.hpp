#pragma once

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

namespace game_develop_autopilot::debugger_ops {

inline std::string format_local_time(const std::tm &ti) {
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
  return std::string(buf);
}

inline std::string format_ms_time(uint64_t ms, std::tm &scratch) {
  const time_t sec = static_cast<time_t>(ms / 1000);
#ifdef _WIN32
  if (localtime_s(&scratch, &sec) != 0) return "??:??:??";
#else
  if (localtime_r(&sec, &scratch) == nullptr) return "??:??:??";
#endif
  return format_local_time(scratch);
}

inline std::string format_ms_time(uint64_t ms) {
  std::tm scratch{};
  return format_ms_time(ms, scratch);
}

} // namespace game_develop_autopilot::debugger_ops
