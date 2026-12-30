#include "app/commands/composed_exec.hpp"

#include <algorithm>
#include <chrono>

#include "app/commands/helpers.hpp"
#include "app/commands/context.hpp"
#include "app/output.hpp"
#include "model/exit_codes.hpp"
#include "model/json_parse.hpp"
#include "platform/platform.hpp"
#include "services/journal/cli_operation_log.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

constexpr std::size_t kMaxProgramSteps = 1024;
constexpr std::string_view kProgramPrefix = "{\"steps\":[";
constexpr std::string_view kProgramSuffix = "]}";
constexpr std::size_t kFrameEnvelopeReserve = 4096;
constexpr int kMaxConsecutivePollFailures = 5;
constexpr std::int64_t kMaxFailureBackoffMillis = 800;

std::size_t program_frame_overhead() {
  constexpr std::size_t kStatic =
      kFrameEnvelopeReserve + kProgramPrefix.size() + kProgramSuffix.size();
  const std::size_t limit = services::session::SessionLimits{}.max_frame_bytes;
  return limit > kStatic ? kStatic : limit;
}

std::size_t escaped_string_bytes(std::string_view value) {
  std::size_t bytes = 2;
  for (unsigned char byte : value) {
    if (byte == '"' || byte == '\\' || byte == '\b' || byte == '\t' ||
        byte == '\n' || byte == '\f' || byte == '\r') {
      bytes += 2;
    } else if (byte < 0x20) {
      bytes += 6;
    } else {
      bytes += 1;
    }
  }
  return bytes;
}

}  // namespace


int Program::append(const CommandContext& context, const spec::InvocationPlan& plan) {
  const auto verb = spec::verb_name(plan.verb);
  if (command.empty()) command = verb;
  const auto prefix = command == "batch" ? "step " + std::to_string(count + 1) + ": " : "";
  if (!plan.confirm && spec::requires_confirmation(plan)) {
    return report_failure(context, command, prefix + "confirmation required for " + verb,
                          "pass --confirm on this step", 4, false, true);
  }
  std::string step;
  std::string error;
  if (!spec::plan_to_json(plan, step, error)) {
    return report_failure(context, command, prefix + error, {}, 3, false, true);
  }
  const std::size_t separator = count > 0 ? 1 : 0;
  const std::size_t projected = program_frame_overhead() + steps_escaped_bytes +
                                separator + escaped_string_bytes(step);
  if (count >= kMaxProgramSteps ||
      projected > services::session::SessionLimits{}.max_frame_bytes) {
    return report_failure(context, command, "program exceeds 1024 steps or 4 MiB", {}, 3, false, true);
  }
  model::JsonValue item = model::JsonValue::object();
  item.set("verb", model::JsonValue::string(verb));
  model::JsonValue ref = model::JsonValue::object();
  ref.set("dimension", model::JsonValue::string(plan.ref.dimension));
  ref.set("value", model::JsonValue::string(plan.ref.value));
  item.set("ref", std::move(ref));
  if (!plan.member.kind.empty()) {
    model::JsonValue member = model::JsonValue::object();
    member.set("kind", model::JsonValue::string(plan.member.kind));
    member.set("name", model::JsonValue::string(plan.member.name));
    item.set("member", std::move(member));
  }
  item.set("confirm", model::JsonValue::boolean(plan.confirm));
  item.set("requires_confirm", model::JsonValue::boolean(spec::requires_confirmation(plan)));
  if (!plan.as.empty()) item.set("as", model::JsonValue::string(plan.as));
  preview.push_back(std::move(item));
  if (count++ != 0) steps += ",";
  steps += step;
  steps_escaped_bytes += separator + escaped_string_bytes(step);
  return 0;
}

bool pending_task_from_result(const model::JsonValue& result, PendingTask& out, bool pending_envelope) {
  out = PendingTask();
  if (!result.is_object()) return false;
  const model::JsonValue* state = result.find("state");
  const model::JsonValue* task_id = result.find("task_id");
  if (state == nullptr || !state->is_string() || task_id == nullptr || !task_id->is_string() ||
      task_id->as_string().empty()) {
    return false;
  }
  if (!pending_envelope && state->as_string() != "running" &&
      state->as_string() != "pending" && state->as_string() != "blocked") {
    return false;
  }
  out.task_id = task_id->as_string();
  const model::JsonValue* generation = result.find("generation");
  if (generation != nullptr && generation->is_number()) {
    out.generation = static_cast<std::int64_t>(generation->as_number());
  }
  return true;
}

bool task_state_is_terminal(std::string_view state) {
  return state == "succeeded" || state == "failed" || state == "cancelled";
}

bool task_poll_outcome(const model::JsonValue& poll_result, std::string& state,
                       model::JsonValue& payload, std::string& error_message,
                       int* error_code) {
  state.clear();
  error_message.clear();
  if (error_code != nullptr) *error_code = 0;
  if (!poll_result.is_object()) return false;
  const model::JsonValue* state_value = poll_result.find("state");
  if (state_value == nullptr || !state_value->is_string()) return false;
  state = state_value->as_string();
  if (state == "succeeded") {
    const auto* value = poll_result.find("result");
    std::string error;
    if (value && value->is_object()) payload = *value;
    else if (!value || !value->is_string() || !model::parse_json(value->as_string(), payload, error) ||
             !payload.is_object()) {
      error_message = "invalid program result";
      return false;
    }
    if (const auto* id = poll_result.find("task_id")) payload.set("task_id", *id);
    return true;
  }
  if (task_state_is_terminal(state)) {
    if (error_code != nullptr) {
      const model::JsonValue* code = poll_result.find("error");
      if (code != nullptr && code->is_number()) *error_code = static_cast<int>(code->as_number());
    }
    const model::JsonValue* message = poll_result.find("error_message");
    std::string raw = message != nullptr && message->is_string() ? message->as_string() : std::string();
    error_message = raw;
    if (!raw.empty()) {
      model::JsonValue parsed;
      std::string parse_error;
      if (model::parse_json(raw, parsed, parse_error) && parsed.is_object()) {
        const auto* inner = parsed.find("error");
        if (!inner || !inner->is_string()) inner = parsed.find("message");
        if (const auto* steps = parsed.find("results"); steps && steps->is_array()) {
          payload = model::JsonValue::object();
          payload.set("results", *steps);
        }
        if (inner != nullptr && inner->is_string() && !inner->as_string().empty()) {
          error_message = inner->as_string();
        }
      }
    }
    if (error_message.empty()) error_message = state;
  }
  return false;
}

TaskWaitResult await_pending_task(const TaskPollFetch& fetch, std::int64_t budget_millis,
                                  std::int64_t interval_millis) {
  TaskWaitResult outcome;
  if (!fetch) return outcome;
  const std::chrono::steady_clock::time_point deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(budget_millis);
  const std::int64_t base_interval = interval_millis > 0 ? interval_millis : 1;
  int consecutive_failures = 0;
  while (true) {
    const NativeCall call = fetch();
    if (call.ok) {
      consecutive_failures = 0;
      std::string state;
      model::JsonValue payload;
      std::string error_message;
      int error_code = 0;
      const bool succeeded = task_poll_outcome(call.result, state, payload, error_message, &error_code);
      outcome.state = state;
      if (task_state_is_terminal(state)) {
        outcome.terminal = true;
        outcome.succeeded = succeeded;
        outcome.payload = std::move(payload);
        outcome.error_message = error_message;
        outcome.error_code = error_code;
        return outcome;
      }
    } else {
      ++consecutive_failures;
      if (consecutive_failures >= kMaxConsecutivePollFailures) {
        outcome.terminal = true;
        outcome.succeeded = false;
        outcome.error_message = call.message.empty() ? "native task polling failed" : call.message;
        outcome.exit_code = call.exit_code > 0 ? call.exit_code : 2;
        outcome.request_sent = call.request_sent;
        return outcome;
      }
    }
    if (std::chrono::steady_clock::now() >= deadline) return outcome;
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now()).count();
    if (remaining <= 0) return outcome;
    std::int64_t delay = base_interval;
    if (consecutive_failures > 0) {
      const int shift = std::min(consecutive_failures - 1, 6);
      delay = std::min<std::int64_t>(kMaxFailureBackoffMillis, base_interval * (1LL << shift));
    }
    platform::sleep_millis(std::min<std::int64_t>(remaining, delay));
    if (std::chrono::steady_clock::now() >= deadline) return outcome;
  }
}

static int execute_request(const CommandContext& context, const std::string& command,
                           const std::string& method, services::gcp::RequestParam param,
                           const ChannelFactory& factory) {
  const spec::OptionsView fallback_options;
  const spec::OptionsView& options =
      context.options != nullptr ? *context.options : fallback_options;
  const target::TargetResult resolution =
      target::resolve_native_target(selector_from(context.options), context.cwd,
                                    context.plugin_root);
  services::journal::CliOperationLog& journal = services::journal::CliOperationLog::instance();
  std::string requested_project;
  if (context.options != nullptr) context.options->option_text("project", requested_project);
  const std::string resolved_project = resolution.target.record.project_path;
  const std::string target_project = resolution.ok ? resolved_project : requested_project;
  journal.target_resolved(target_project,
                          resolution.ok ? native_identity(resolution.target) : std::string(),
                          resolution.failure.chain.empty() ? resolution.target.chain : resolution.failure.chain,
                          resolution.ok,
                          resolution.ok ? "native target resolved" : resolution.failure.message);
  if (!resolution.ok) {
    return report_failure(context, command, resolution.failure.message,
                          resolution.failure.suggestion, resolution.failure.exit_code, false, true);
  }
  if (!resolution.target.has_endpoint) {
    return report_failure(context, command,
                          "no native IPC endpoint is available; pass --socket or --id.",
                          std::string(), 2, false, true);
  }
  const NativeCall call = native_call(resolution.target.endpoint, method, {std::move(param)},
                                      native_identity(resolution.target),
                                      request_timeout_millis(options), factory,
                                      auth_timeout_millis(options),
                                      journal.run_id(), journal.project_root());
  if (!call.ok) {
    return report_failure(context, command, call.message, call.suggestion,
                          call.exit_code, call.request_sent, true);
  }
  if (method == "task.get") {
    std::string state, message;
    model::JsonValue result;
    int code = 0;
    if (task_poll_outcome(call.result, state, result, message, &code)) {
      write_payload(context, std::move(result), command, true);
      return 0;
    }
    if (task_state_is_terminal(state)) {
      return report_failure(context, command, message, {},
                            code ? model::exit_value(model::exit_code_for_gcp_error(code)) : 1,
                            true, true, &result);
    }
  }
  const int wait_budget = wait_timeout_millis(options);
  PendingTask pending;
  if (wait_budget > 0 && pending_task_from_result(call.result, pending, call.pending)) {
    const services::session::Endpoint endpoint = resolution.target.endpoint;
    const std::string identity = native_identity(resolution.target);
    const int request_timeout = request_timeout_millis(options);
    const TaskWaitResult waited = await_pending_task(
        [&]() {
          std::vector<services::gcp::RequestParam> params;
          params.push_back({"task_id", pending.task_id});
          if (pending.generation != 0) {
            const std::string generation = std::to_string(pending.generation);
            params.push_back({"generation", generation});
          }
          return native_call(endpoint, "task.get", params, identity, request_timeout, factory,
                             auth_timeout_millis(options), journal.run_id(), journal.project_root());
        },
        wait_budget, 10);
    if (waited.terminal && waited.succeeded) {
      write_payload(context, waited.payload, command, true);
      return 0;
    }
    if (waited.terminal) {
      const int exit_code = waited.exit_code > 0
                                ? waited.exit_code
                                : (waited.error_code == 0
                                       ? 1
                                       : model::exit_value(model::exit_code_for_gcp_error(waited.error_code)));
      return report_failure(context, command, waited.error_message,
                            std::string(), exit_code, waited.request_sent, true, &waited.payload);
    }
  }
  write_payload(context, call.result, command, true);
  return 0;
}

int query_task(const CommandContext& context, const std::string& id) {
  return execute_request(context, "task get", "task.get", {"task_id", id}, {});
}

int execute_composed(const CommandContext& context, Program program, const ChannelFactory& factory) {
  if (!program.count) return report_failure(context, program.command, "empty program", {}, 3, false, true);
  const std::size_t escaped = program.steps_escaped_bytes > 0
                                  ? program.steps_escaped_bytes
                                  : escaped_string_bytes(program.steps);
  if (program_frame_overhead() + escaped >
      services::session::SessionLimits{}.max_frame_bytes) {
    return report_failure(context, program.command, "program exceeds 1024 steps or 4 MiB", {}, 3, false, true);
  }
  program.steps.insert(0, kProgramPrefix);
  program.steps += kProgramSuffix;
  return execute_request(context, program.command, "program.run", {"program", std::move(program.steps)}, factory);
}

}  // namespace app
}  // namespace cli
}  // namespace gda
