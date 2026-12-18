#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <utility>
#include <string>
#include <vector>

#include "core/command_queue.hpp"
#include "runtime/debugger_access.hpp"
#include "runtime/runtime_ops.hpp"

namespace {

using game_develop_autopilot::DebuggerRequestBackend;
using game_develop_autopilot::DebuggerSessionSnapshot;
using game_develop_autopilot::runtime_ops::handle_game_response;
using game_develop_autopilot::runtime_ops::handle_gda_send;
using game_develop_autopilot::runtime_ops::late_results_count;
using game_develop_autopilot::runtime_ops::on_session_ready;
using game_develop_autopilot::runtime_ops::request_sort_key;
using game_develop_autopilot::runtime_ops::set_editor_queue;
using game_develop_autopilot::runtime_ops::wait_pending_completion;
using game_develop_autopilot::runtime_ops::wait_pending_response;

struct SentRequest {
  int32_t session_id = -1;
  std::string payload;
};

struct SentCancel {
  int32_t session_id = -1;
  int64_t request_id = 0;
};

class FakeDebuggerBackend : public DebuggerRequestBackend {
public:
  std::vector<DebuggerSessionSnapshot> sessions() const override {
    std::lock_guard<std::mutex> lock(mutex_);
    return sessions_;
  }

  bool send_request(int32_t session_id,
                    const std::string &payload) const override {
    std::lock_guard<std::mutex> lock(mutex_);
    ++attempts_;
    if (!send_ok_) {
      return false;
    }
    sent_.push_back({session_id, payload});
    return true;
  }

  void send_cancel(int32_t session_id, int64_t request_id) const override {
    std::lock_guard<std::mutex> lock(mutex_);
    cancels_.push_back({session_id, request_id});
  }

  void set_sessions(std::vector<DebuggerSessionSnapshot> sessions) {
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_ = std::move(sessions);
  }

  void set_send_ok(bool send_ok) {
    std::lock_guard<std::mutex> lock(mutex_);
    send_ok_ = send_ok;
  }

  std::vector<SentRequest> sent() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sent_;
  }

  std::vector<SentCancel> cancels() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cancels_;
  }

  int attempts() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return attempts_;
  }

private:
  mutable std::mutex mutex_;
  std::vector<DebuggerSessionSnapshot> sessions_;
  mutable std::vector<SentRequest> sent_;
  mutable std::vector<SentCancel> cancels_;
  bool send_ok_ = true;
  mutable int attempts_ = 0;
};

class GameSessionDispatchFixture : public ::testing::Test {
protected:
  void SetUp() override {
    backend_ = std::make_shared<FakeDebuggerBackend>();
    game_develop_autopilot::set_debugger_request_backend(backend_);
    queue_.drain();
    set_editor_queue(&queue_);
  }

  void TearDown() override {
    set_editor_queue(nullptr);
    game_develop_autopilot::clear_debugger_request_backend();
  }

  int64_t pending_id(const game_develop_autopilot::util::JsonValue &result) const {
    return result.At("request_id").GetInt();
  }

  std::string response_json(int64_t request_id, const std::string &op,
                            bool is_cancel = false) const {
    game_develop_autopilot::util::JsonValue body(
        game_develop_autopilot::util::JsonValue::object_tag);
    body["request_id"] = game_develop_autopilot::util::JsonValue(request_id);
    body["op"] = game_develop_autopilot::util::JsonValue(op);
    if (is_cancel)
      body["is_cancel"] = game_develop_autopilot::util::JsonValue(true);
    body["result"] = game_develop_autopilot::util::JsonValue("ok");
    return body.Dump();
  }

  game_develop_autopilot::CommandQueue queue_;
  std::shared_ptr<FakeDebuggerBackend> backend_;
};

} // namespace

TEST_F(GameSessionDispatchFixture, RuntimeScriptRequiresConfirmationAndCollectsResponseOnce) {
  using game_develop_autopilot::composition::runtime;
  using Json = game_develop_autopilot::util::JsonValue;
  backend_->set_sessions({{0, true, true, true}});
  auto step = Json::Parse(R"({"verb":"exec","ref":{"dimension":"runtime","value":"0"},
                             "call_args":{"code":"return 1"}})");
  EXPECT_FALSE(runtime(step).At("ok").GetBool());
  EXPECT_EQ(backend_->attempts(), 0);
  step["confirm"] = true;
  const auto started = runtime(step);
  ASSERT_TRUE(started.At("ok").GetBool());
  const auto &receipt = started.At("value");
  const auto id = receipt.At("request_id").GetInt();
  EXPECT_GT(id, 0);
  EXPECT_TRUE(receipt.At("pending").GetBool());
  EXPECT_GT(receipt.At("timeout_ms").GetInt(), 0);
  const auto sent = backend_->sent();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_EQ(sent.front().session_id, 0);
  const auto body = Json::Parse(sent.front().payload);
  EXPECT_EQ(body.At("request_id").GetInt(), id);
  EXPECT_EQ(body.At("op").GetString(), "eval");
  EXPECT_EQ(body.At("params").At("action").GetString(), "script");
  EXPECT_EQ(body.At("params").At("source_code").GetString(), "return 1");
  EXPECT_FALSE(body.At("params").Contains("code"));
  const Json poll = Json::Object{{"verb", "get"},
      {"ref", Json::Object{{"dimension", "runtime"}, {"value", std::to_string(id)}}}};
  EXPECT_TRUE(runtime(poll).At("value").At("pending").GetBool());
  handle_game_response(response_json(id, "eval"), 0);
  const auto finished = runtime(poll);
  ASSERT_TRUE(finished.At("ok").GetBool());
  EXPECT_FALSE(finished.At("value").At("pending").GetBool());
  EXPECT_EQ(finished.At("value").At("request_id").GetInt(), id);
  EXPECT_TRUE(finished.At("value").Contains("result"));
  EXPECT_FALSE(runtime(poll).At("ok").GetBool());
  EXPECT_EQ(backend_->attempts(), 1);
}

TEST_F(GameSessionDispatchFixture, SingleReadySessionIsAutoSelected) {
  backend_->set_sessions({{7, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);
  const auto sent = backend_->sent();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_EQ(sent[0].session_id, 7);
  std::string detail;
  game_develop_autopilot::runtime_ops::discard_pending(request_id, detail);
}

TEST_F(GameSessionDispatchFixture, MultipleReadySessionsRejectBeforeAnySend) {
  backend_->set_sessions({{7, true, true, true}, {8, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000);
  ASSERT_NE(result.Find("error"), nullptr);
  ASSERT_NE(result.Find("code"), nullptr);
  EXPECT_EQ(result["code"].GetString(), "ambiguous_session");
  EXPECT_TRUE(backend_->sent().empty());
  EXPECT_EQ(backend_->attempts(), 0);
}

TEST_F(GameSessionDispatchFixture, ExplicitSessionTargetsOnlyRequestedSession) {
  backend_->set_sessions({{7, true, true, true}, {8, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 8);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);
  const auto sent = backend_->sent();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_EQ(sent[0].session_id, 8);
  std::string detail;
  game_develop_autopilot::runtime_ops::discard_pending(request_id, detail);
}

TEST_F(GameSessionDispatchFixture, InvalidSessionIsRejectedBeforeSend) {
  backend_->set_sessions({{7, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 99);
  ASSERT_NE(result.Find("code"), nullptr);
  EXPECT_EQ(result["code"].GetString(), "invalid_session");
  EXPECT_TRUE(backend_->sent().empty());
}

TEST_F(GameSessionDispatchFixture, TimeoutCancelsOnlyTheSelectedSession) {
  backend_->set_sessions({{3, true, true, true}, {4, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 3);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);
  const game_develop_autopilot::util::JsonValue timeout = wait_pending_response(request_id, 1);
  ASSERT_NE(timeout.Find("error"), nullptr);
  const auto cancels = backend_->cancels();
  ASSERT_EQ(cancels.size(), 1u);
  EXPECT_EQ(cancels[0].session_id, 3);
  EXPECT_EQ(cancels[0].request_id, request_id);
}

TEST_F(GameSessionDispatchFixture, QueuedExplicitRequestWaitsForTargetReady) {
  backend_->set_sessions({{1, true, false, false}, {2, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 1);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);
  EXPECT_TRUE(backend_->sent().empty());

  on_session_ready(2);
  EXPECT_TRUE(backend_->sent().empty());

  backend_->set_sessions({{1, true, true, true}, {2, true, true, true}});
  on_session_ready(1);
  const auto sent = backend_->sent();
  ASSERT_EQ(sent.size(), 1u);
  EXPECT_EQ(sent[0].session_id, 1);
  std::string detail;
  game_develop_autopilot::runtime_ops::discard_pending(request_id, detail);
}

TEST_F(GameSessionDispatchFixture, QueuedImplicitRequestFailsIfMultipleBecomeReady) {
  backend_->set_sessions({{1, true, false, false}, {2, true, false, false}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);
  backend_->set_sessions({{1, true, true, true}, {2, true, true, true}});
  on_session_ready(1);
  EXPECT_TRUE(backend_->sent().empty());
  const game_develop_autopilot::util::JsonValue response = wait_pending_response(request_id, 10);
  ASSERT_NE(response.Find("code"), nullptr);
  EXPECT_EQ(response["code"].GetString(), "ambiguous_session");
}

TEST_F(GameSessionDispatchFixture, SendFailureReturnsErrorWithoutRequestId) {
  backend_->set_sessions({{1, true, true, true}});
  backend_->set_send_ok(false);
  const auto result = handle_gda_send("status", game_develop_autopilot::util::JsonValue::Object{}, 1000);
  EXPECT_EQ(result.At("code").GetString(), "send_failed");
  EXPECT_EQ(backend_->attempts(), 1);
  EXPECT_TRUE(backend_->sent().empty());
}

TEST_F(GameSessionDispatchFixture, MatchingSessionAndOpResponseCompletesPending) {
  backend_->set_sessions({{7, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 7);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);

  handle_game_response(response_json(request_id, "status"), 7);
  EXPECT_TRUE(wait_pending_completion(request_id, 10));
  const game_develop_autopilot::util::JsonValue response =
      wait_pending_response(request_id, 10);
  EXPECT_EQ(response.Find("error"), nullptr);
}

TEST_F(GameSessionDispatchFixture, CrossSessionForgedResponseIsRejected) {
  backend_->set_sessions({{7, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 7);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);
  const size_t late_before = late_results_count();

  handle_game_response(response_json(request_id, "status"), 8);
  EXPECT_FALSE(wait_pending_completion(request_id, 1));
  EXPECT_EQ(late_results_count(), late_before);

  std::string detail;
  game_develop_autopilot::runtime_ops::discard_pending(request_id, detail);
}

TEST_F(GameSessionDispatchFixture, MismatchedOpResponseIsRejected) {
  backend_->set_sessions({{7, true, true, true}});
  const game_develop_autopilot::util::JsonValue result = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 7);
  const int64_t request_id = pending_id(result);
  ASSERT_GT(request_id, 0);

  handle_game_response(response_json(request_id, "eval"), 7);
  EXPECT_FALSE(wait_pending_completion(request_id, 1));

  std::string detail;
  game_develop_autopilot::runtime_ops::discard_pending(request_id, detail);
}

TEST_F(GameSessionDispatchFixture, CancelAcknowledgementDoesNotEnterLateResults) {
  const size_t late_before = late_results_count();
  handle_game_response(response_json(900001, "cancel", true), 7);
  EXPECT_EQ(late_results_count(), late_before);

  game_develop_autopilot::util::JsonValue cancelled_body(
      game_develop_autopilot::util::JsonValue::object_tag);
  cancelled_body["request_id"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(900002));
  cancelled_body["op"] = game_develop_autopilot::util::JsonValue("cancel");
  cancelled_body["cancelled"] = game_develop_autopilot::util::JsonValue(true);
  handle_game_response(cancelled_body.Dump(), 7);
  EXPECT_EQ(late_results_count(), late_before);
}

TEST_F(GameSessionDispatchFixture, RequestIdsAreUnpredictableWithMonotonicSortKeys) {
  backend_->set_sessions({{7, true, true, true}});
  const game_develop_autopilot::util::JsonValue first = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 7);
  const game_develop_autopilot::util::JsonValue second = handle_gda_send(
      "status", game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag), 1000, false, true, 7);
  const int64_t first_id = pending_id(first);
  const int64_t second_id = pending_id(second);
  ASSERT_GT(first_id, 1000000);
  ASSERT_GT(second_id, 1000000);
  EXPECT_NE(first_id, second_id);
  EXPECT_GT(request_sort_key(second_id), request_sort_key(first_id));

  std::string detail;
  game_develop_autopilot::runtime_ops::discard_pending(first_id, detail);
  game_develop_autopilot::runtime_ops::discard_pending(second_id, detail);
}
