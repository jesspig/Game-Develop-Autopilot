#include "app/commands/composed_exec.hpp"

#include <algorithm>
#include <chrono>

#include "app/commands/helpers.hpp"
#include "app/commands/context.hpp"
#include "app/output.hpp"
#include "model/exit_codes.hpp"
#include "model/json_parse.hpp"
#include "platform/platform.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

std::string locator_for(const spec::InvocationPlan& plan) {
  return plan.ref.dimension + ":" + plan.ref.value;
}

std::string method_for(const spec::InvocationPlan& plan) {
  using spec::Verb;
  switch (plan.verb) {
    case Verb::kGet: return "get";
    case Verb::kSet: return plan.member.name.find('.') != std::string::npos ? "set_indexed" : "set";
    case Verb::kList: return "list";
    case Verb::kCall: return plan.member.name;
    case Verb::kSignal: return "emit_signal";
    case Verb::kTree: return "get_scene_tree";
    case Verb::kResource: return "resource_load";
    case Verb::kFile: return "read_file";
    case Verb::kExec: return "execute_script";
    case Verb::kTxn: return "create_editor_undo_redo_action";
    case Verb::kWatch: return "create_timer";
  }
  return std::string();
}

}  // namespace

ApiInvocation plan_to_api_invocation(const spec::InvocationPlan& plan) {
  ApiInvocation out;
  out.tool = "api_call";
  model::JsonValue args = model::JsonValue::object();
  if (plan.verb == spec::Verb::kCall && plan.ref.dimension == "process") {
    out.tool = plan.ref.value;
    if (plan.call_args.is_object()) args = plan.call_args;
    if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kList) {
    out.tool = "api_list";
    args.set("locator", model::JsonValue::string(locator_for(plan)));
    args.set("what", model::JsonValue::string(plan.member.name.empty() ? "properties" : plan.member.name));
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kTree) {
    out.tool = "get_scene_tree";
    if (plan.call_args.is_object()) args = plan.call_args;
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kExec) {
    out.tool = "execute_script";
    if (plan.call_args.is_object()) args = plan.call_args;
    if (plan.value.is_string()) args.set("expression", plan.value);
    if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kFile) {
    out.tool = "os_file_text";
    if (plan.call_args.is_object()) args = plan.call_args;
    if (args.find("action") == nullptr) args.set("action", model::JsonValue::string("read"));
    std::string path;
    if (plan.value.is_string()) path = plan.value.as_string();
    else if (!plan.member.name.empty()) path = plan.member.name;
    else path = plan.ref.value;
    if (!path.empty()) args.set("path", model::JsonValue::string(path));
    if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kResource) {
    out.tool = "resource_load";
    if (plan.call_args.is_object()) args = plan.call_args;
    if (args.find("action") == nullptr) args.set("action", model::JsonValue::string("load"));
    std::string path;
    if (plan.value.is_string()) path = plan.value.as_string();
    else if (plan.ref.dimension == "resource") path = plan.ref.value;
    else if (!plan.member.name.empty()) path = plan.member.name;
    else path = plan.ref.value;
    if (!path.empty()) args.set("path", model::JsonValue::string(path));
    if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kTxn) {
    out.tool = "editor_undo";
    if (plan.call_args.is_object()) args = plan.call_args;
    if (args.find("action") == nullptr) args.set("action", model::JsonValue::string("create"));
    std::string name;
    if (plan.value.is_string()) name = plan.value.as_string();
    else name = plan.member.name;
    if (!name.empty()) args.set("name", model::JsonValue::string(name));
    if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
    out.args = std::move(args);
    return out;
  }
  if (plan.verb == spec::Verb::kWatch) {
    out.tool = "game_scene_tree";
    if (plan.call_args.is_object()) args = plan.call_args;
    if (args.find("action") == nullptr) args.set("action", model::JsonValue::string("create_timer"));
    if (plan.value.is_number()) args.set("delay_sec", plan.value);
    if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
    out.args = std::move(args);
    return out;
  }
  args.set("locator", model::JsonValue::string(locator_for(plan)));
  args.set("method", model::JsonValue::string(method_for(plan)));

  model::JsonValue call_args = model::JsonValue::array();
  if (!plan.member.name.empty() && plan.verb != spec::Verb::kCall) {
    std::string member_name = plan.member.name;
    if (plan.verb == spec::Verb::kSet) {
      std::replace(member_name.begin(), member_name.end(), '.', ':');
    }
    call_args.push(model::JsonValue::string(member_name));
  }
  if (!plan.value.is_null()) call_args.push(plan.value);
  for (const model::JsonValue& item : plan.call_args.items()) call_args.push(item);
  for (const std::string& flag : plan.flags) call_args.push(model::JsonValue::string(flag));
  args.set("args", call_args);
  if (!plan.type_hint.empty()) args.set("type_hint", model::JsonValue::string(plan.type_hint));
  if (plan.confirm) args.set("confirm", model::JsonValue::boolean(true));
  out.args = std::move(args);
  return out;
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
  if (!pending_envelope && state->as_string() != "running" && state->as_string() != "pending") return false;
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
    payload = model::JsonValue::object();
    payload.set("status", model::JsonValue::string("ok"));
    const model::JsonValue* result_value = poll_result.find("result");
    if (result_value != nullptr && result_value->is_string()) {
      payload.set("payload", model::JsonValue::string(result_value->as_string()));
    } else if (result_value != nullptr && !result_value->is_null()) {
      payload.set("payload", *result_value);
    } else {
      payload.set("payload", model::JsonValue::string(""));
    }
    const model::JsonValue* task_id = poll_result.find("task_id");
    payload.set("task_id", task_id != nullptr && task_id->is_string()
                                   ? *task_id
                                   : model::JsonValue::string(""));
    payload.set("artifact_id", model::JsonValue::string(""));
    payload.set("digest", model::JsonValue::string(""));
    payload.set("bytes", model::JsonValue::number(0));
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
        const model::JsonValue* inner = parsed.find("message");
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
  while (true) {
    const NativeCall call = fetch();
    if (call.ok) {
      std::string state;
      model::JsonValue payload;
      std::string error_message;
      int error_code = 0;
      const bool succeeded = task_poll_outcome(call.result, state, payload, error_message, &error_code);
      outcome.state = state;
      if (task_state_is_terminal(state)) {
        outcome.terminal = true;
        outcome.succeeded = succeeded;
        outcome.payload = payload;
        outcome.error_message = error_message;
        outcome.error_code = error_code;
        return outcome;
      }
    }
    if (std::chrono::steady_clock::now() >= deadline) return outcome;
    platform::sleep_millis(interval_millis > 0 ? interval_millis : 1);
  }
}
int execute_composed(const CommandContext& context, const spec::InvocationPlan& plan,
                      const ChannelFactory& factory) {
  ApiInvocation invocation = plan_to_api_invocation(plan);
  const target::TargetResult resolution =
      target::resolve_native_target(selector_from(*context.options), context.targets,
                                    context.cwd, context.plugin_root);
  if (!resolution.ok) {
    return report_failure(context, spec::verb_name(plan.verb), resolution.failure.message,
                          resolution.failure.suggestion, resolution.failure.exit_code, false, true);
  }
  if (!resolution.target.has_endpoint) {
    return report_failure(context, spec::verb_name(plan.verb),
                          "no native IPC endpoint is available; pass --socket or --id.",
                          std::string(), 2, false, true);
  }
  std::string args_file;
  if (context.options->option_text("argsFileText", args_file) && !args_file.empty()) {
    std::string content;
    std::string read_error;
    if (!platform::fs_read_file(args_file, content, read_error)) {
      return report_failure(context, spec::verb_name(plan.verb),
                            "cannot read args file: " + args_file + ": " + read_error,
                            std::string(), 3, false, true);
    }
    model::JsonValue extra;
    std::string parse_error;
    if (!model::parse_json(content, extra, parse_error)) {
      return report_failure(context, spec::verb_name(plan.verb),
                            "invalid JSON in args file: " + parse_error, std::string(), 3, false, true);
    }
    if (extra.is_object()) {
      for (const model::JsonValue::Member& member : extra.members()) {
        invocation.args.set(member.first, member.second);
      }
    } else if (extra.is_array() && invocation.tool == "api_call") {
      invocation.args.set("args", extra);
    } else {
      return report_failure(context, spec::verb_name(plan.verb),
                            "args file must contain a JSON object (or an array for api_call verbs)",
                            std::string(), 3, false, true);
    }
  }
  if (plan.confirm) invocation.args.set("confirm", model::JsonValue::boolean(true));
  const NativeCall call = native_tool_call(resolution.target.endpoint, invocation.tool,
                                           encode_json_object_params(invocation.args),
                                           native_identity(resolution.target),
                                           request_timeout_millis(*context.options), factory,
                                           auth_timeout_millis(*context.options));
  if (!call.ok) {
    return report_failure(context, spec::verb_name(plan.verb), call.message, call.suggestion,
                          call.exit_code, call.request_sent, true);
  }
  const int wait_budget = wait_timeout_millis(*context.options);
  PendingTask pending;
  if (wait_budget > 0 && pending_task_from_result(call.result, pending, call.pending)) {
    const services::session::Endpoint endpoint = resolution.target.endpoint;
    const std::string identity = native_identity(resolution.target);
    const int request_timeout = request_timeout_millis(*context.options);
    const TaskWaitResult waited = await_pending_task(
        [&]() {
          std::vector<services::gcp::RequestParam> params;
          params.push_back({"task_id", pending.task_id, ""});
          if (pending.generation != 0) {
            const std::string generation = std::to_string(pending.generation);
            params.push_back({"generation", generation, generation});
          }
          return native_call(endpoint, "task.get", params, identity, request_timeout, factory,
                             auth_timeout_millis(*context.options));
        },
        wait_budget, 200);
    if (waited.terminal && waited.succeeded) {
      write_payload(context, waited.payload, spec::verb_name(plan.verb), true);
      return 0;
    }
    if (waited.terminal) {
      const int exit_code =
          model::exit_value(model::exit_code_for_gcp_error(waited.error_code));
      return report_failure(context, spec::verb_name(plan.verb), waited.error_message,
                            std::string(), exit_code, true, true);
    }
  }
  write_payload(context, call.result, spec::verb_name(plan.verb), true);
  return 0;
}

}  // namespace app
}  // namespace cli
}  // namespace gda
