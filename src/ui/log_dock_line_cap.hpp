#pragma once

namespace game_develop_autopilot::ui_detail {

inline constexpr int kLogDockLineLimit = 5000;

template <typename CountFn, typename RemoveFn>
inline void trim_log_paragraphs(CountFn count, RemoveFn remove, int limit) {
  while (count() > limit) remove(0);
}

} // namespace game_develop_autopilot::ui_detail
