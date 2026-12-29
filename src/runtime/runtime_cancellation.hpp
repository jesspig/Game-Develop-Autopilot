#pragma once

#include <cstdint>
#include <mutex>

namespace game_develop_autopilot::runtime_ops_detail {

class ErrorBreakSuppression {
 public:
  bool acquire() {
    std::lock_guard<std::mutex> lock(mtx_);
    ++owners_;
    const bool first = owners_ == 1;
    if (first) active_ = true;
    return first;
  }
  bool release() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (owners_ > 0) --owners_;
    if (owners_ == 0 && active_) {
      active_ = false;
      return true;
    }
    return false;
  }
  int owners() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return owners_;
  }
  bool active() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return active_;
  }
 private:
  mutable std::mutex mtx_;
  int owners_ = 0;
  bool active_ = false;
};

struct CancellationOrderState {
  bool restored = false;
  bool pending_cleared = false;
};

template <typename Restore>
inline void finish_cancellation_under_lock(CancellationOrderState &state,
                                           int released, Restore &&restore) {
  for (int i = 0; i < released; ++i) restore();
  state.restored = true;
  state.pending_cleared = true;
}

} // namespace game_develop_autopilot::runtime_ops_detail
