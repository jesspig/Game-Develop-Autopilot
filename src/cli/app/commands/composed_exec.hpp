#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands/context.hpp"
#include "app/native.hpp"
#include "model/json_value.hpp"
#include "spec/invocation_plan.hpp"

namespace gda {
namespace cli {
namespace app {

struct Program {
  std::string steps;
  std::size_t steps_escaped_bytes = 0;
  std::size_t count = 0;
  std::string command;
  std::vector<model::JsonValue> preview;

  int append(const CommandContext& context, const spec::InvocationPlan& plan);
};

struct PendingTask {
  std::string task_id;
  std::int64_t generation = 0;
};

struct TaskWaitResult {
  bool terminal = false;
  bool succeeded = false;
  std::string state;
  model::JsonValue payload;
  std::string error_message;
  int error_code = 0;
  int exit_code = 0;
  bool request_sent = true;
};

using TaskPollFetch = std::function<NativeCall()>;

bool pending_task_from_result(const model::JsonValue& result, PendingTask& out, bool pending_envelope = false);

bool task_state_is_terminal(std::string_view state);

bool task_poll_outcome(const model::JsonValue& poll_result, std::string& state,
                       model::JsonValue& payload, std::string& error_message,
                       int* error_code = nullptr);

TaskWaitResult await_pending_task(const TaskPollFetch& fetch, std::int64_t budget_millis,
                                  std::int64_t interval_millis);

int query_task(const CommandContext& context, const std::string& id);

int execute_composed(const CommandContext& context, Program program,
                      const ChannelFactory& factory = ChannelFactory());

}  // namespace app
}  // namespace cli
}  // namespace gda