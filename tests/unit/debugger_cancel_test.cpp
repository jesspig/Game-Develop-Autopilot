#include "runtime/debugger_access.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

using game_develop_autopilot::DebuggerRequestBackend;
using game_develop_autopilot::DebuggerSessionSnapshot;
using game_develop_autopilot::clear_debugger_request_backend;
using game_develop_autopilot::debugger_active_session_ids;
using game_develop_autopilot::debugger_send_cancel;
using game_develop_autopilot::set_debugger_request_backend;

namespace {

class RecordingBackend : public DebuggerRequestBackend {
 public:
  std::vector<DebuggerSessionSnapshot> sessions() const override {
    return sessions_;
  }
  bool send_request(int32_t session_id, const std::string &payload) const override {
    requests_.push_back({session_id, payload});
    return true;
  }
  void send_cancel(int32_t session_id, int64_t request_id) const override {
    cancels_.push_back({session_id, request_id});
  }

  std::vector<DebuggerSessionSnapshot> sessions_;
  mutable std::vector<std::pair<int32_t, std::string>> requests_;
  mutable std::vector<std::pair<int32_t, int64_t>> cancels_;
};

} // namespace

TEST(DebuggerCancelTest, BackendCancelOnlyForwardsToActiveSession) {
  auto backend = std::make_shared<RecordingBackend>();
  backend->sessions_ = {{1, true, true, true}, {2, false, false, false}};
  set_debugger_request_backend(backend);
  debugger_send_cancel(1, 77);
  debugger_send_cancel(2, 78);
  debugger_send_cancel(99, 79);
  EXPECT_EQ(debugger_active_session_ids(), (std::vector<int32_t>{1}));
  clear_debugger_request_backend();
  ASSERT_EQ(backend->cancels_.size(), 1u);
  EXPECT_EQ(backend->cancels_[0].first, 1);
  EXPECT_EQ(backend->cancels_[0].second, 77);
}
