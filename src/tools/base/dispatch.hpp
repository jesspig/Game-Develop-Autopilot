#ifndef GDA_DISPATCH_HPP
#define GDA_DISPATCH_HPP

#include "core/command_queue.hpp"
#include <chrono>
#include <cstdint>
#include <exception>
#include <optional>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include "util/json_value.hpp"
#include "util/tool_outcome.hpp"
#include <tools/base/tool_invoke.hpp>

namespace game_develop_autopilot {
namespace dispatch {

using HandlerFn = std::function<game_develop_autopilot::util::JsonValue(const game_develop_autopilot::util::JsonValue &)>;

using HandlerMap = std::unordered_map<std::string, HandlerFn>;

void replace_handlers(HandlerMap handlers, HandlerMap meta_handlers);
void clear_handlers();

int64_t main_thread_wait_budget_ms(uint32_t tool_flags, int64_t default_ms,
                                   int64_t health_ms, int64_t long_blocking_ms);

int64_t dispatch_wait_long_blocking_ms();

std::string main_thread_timeout_message(const std::string &label,
                                        int64_t waited_ms,
                                        bool cancelled_before_execution);

game_develop_autopilot::util::JsonValue main_thread_timeout_result(const std::string &label,
                                          int64_t waited_ms,
                                          bool cancelled_before_execution);

std::string dispatch_exception_message(const std::string &name,
                                       const std::string &reason,
                                       const game_develop_autopilot::util::JsonValue &args);

game_develop_autopilot::util::JsonValue queue_unavailable_result(const std::string &name,
                                        const std::string &reason);

game_develop_autopilot::util::JsonValue queue_unavailable_result(const std::string &name,
                                        const std::string &reason,
                                        const CommandQueue::Stats &stats,
                                        int64_t oldest_pending_ms,
                                        int64_t last_drain_age_ms,
                                        int64_t waited_ms);

game_develop_autopilot::util::JsonValue dispatch_timeout_result(const std::string &name,
                                       int64_t waited_ms,
                                       const CommandQueue::Stats &stats,
                                       int64_t oldest_pending_ms,
                                       int64_t last_drain_age_ms,
                                       bool cancelled_before_execution,
                                       bool health);

game_develop_autopilot::util::JsonValue exec_timeout_result(int64_t timeout_ms,
                                   int64_t execution_time_ms);

struct SubmitRequest {
  std::string label;
  int64_t budget_ms = 0;
  uint32_t flags = 0;
  bool tool_error_result = false;
  bool check_inline_budget = false;
  CommandQueue::Execution *execution = nullptr;
};

struct SubmitOutcome {
  bool ok = false;
  bool timed_out = false;
  bool cancelled = false;
  int64_t waited_ms = 0;
  std::string error;
  game_develop_autopilot::util::JsonValue result{game_develop_autopilot::util::JsonValue::object_tag};
};

SubmitOutcome submit_with_budget(CommandQueue &queue, const SubmitRequest &request,
                                 std::function<game_develop_autopilot::util::JsonValue()> fn);

inline SubmitRequest make_submit_request(const std::string &label, int64_t budget_ms,
                                         uint32_t flags = 0,
                                         bool tool_error_result = false,
                                         bool check_inline_budget = true) {
  SubmitRequest request;
  request.label = label;
  request.budget_ms = budget_ms;
  request.flags = flags;
  request.tool_error_result = tool_error_result;
  request.check_inline_budget = check_inline_budget;
  return request;
}

template <typename State, typename Fn>
std::function<game_develop_autopilot::util::JsonValue()> bind_state_task(
    const std::shared_ptr<State> &state, Fn fn) {
  return [state, fn]() {
    fn(*state);
    return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
  };
}


game_develop_autopilot::util::JsonValue resolve_deferred_wait(const std::string &name,
                                      game_develop_autopilot::util::JsonValue result);

bool has_deferred_marker(const game_develop_autopilot::util::JsonValue &result);

struct DepthContext {
  int depth = 0;
  std::string trace_id;
  std::string span_id;
  std::string request_id;
};

DepthContext capture_depth_context();
int current_depth();

class ScopedDepthContext {
public:
  explicit ScopedDepthContext(const DepthContext &ctx);
  ~ScopedDepthContext();
  ScopedDepthContext(const ScopedDepthContext &) = delete;
  ScopedDepthContext &operator=(const ScopedDepthContext &) = delete;

private:
  int saved_depth_ = 0;
  std::optional<tools::ScopedTraceContext> trace_scope_;
};

game_develop_autopilot::util::JsonValue call_handler(const std::string &name,
                            const game_develop_autopilot::util::JsonValue &args,
                            const DepthContext &depth_ctx = {},
                            CommandQueue::Execution *execution = nullptr);

game_develop_autopilot::util::ToolOutcome call_handler_outcome(
    const std::string &name, const game_develop_autopilot::util::JsonValue &args,
    const DepthContext &depth_ctx = {});

game_develop_autopilot::util::JsonValue export_blocked_json_result();

std::string export_blocked_error_text();

std::optional<std::string> resolve_alias_canonical(const std::string &name);

} // namespace dispatch
} // namespace game_develop_autopilot

#endif
