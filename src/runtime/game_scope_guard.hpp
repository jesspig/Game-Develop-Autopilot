#pragma once

#include <utility>

namespace game_develop_autopilot::runtime::game_bridge {

template <typename Cleanup>
class ScopeExitGuard {
 public:
  explicit ScopeExitGuard(Cleanup cleanup)
      : cleanup_(std::move(cleanup)), active_(true) {}
  ScopeExitGuard(const ScopeExitGuard &) = delete;
  ScopeExitGuard &operator=(const ScopeExitGuard &) = delete;
  ~ScopeExitGuard() {
    if (active_) cleanup_();
  }
  void release() { active_ = false; }

 private:
  Cleanup cleanup_;
  bool active_;
};

template <typename Cleanup>
ScopeExitGuard<Cleanup> make_scope_exit_guard(Cleanup cleanup) {
  return ScopeExitGuard<Cleanup>(std::move(cleanup));
}

} // namespace game_develop_autopilot::runtime::game_bridge
