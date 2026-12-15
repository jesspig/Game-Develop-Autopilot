#include "app/commands/composed_exec.hpp"

#include "app/commands/helpers.hpp"
#include "app/commands/context.hpp"
#include "app/output.hpp"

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
    call_args.push(model::JsonValue::string(plan.member.name));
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
  if (plan.confirm) invocation.args.set("confirm", model::JsonValue::boolean(true));
  const NativeCall call = native_tool_call(resolution.target.endpoint, invocation.tool,
                                           encode_json_object_params(invocation.args),
                                           native_identity(resolution.target),
                                           request_timeout_millis(*context.options), factory);
  if (!call.ok) {
    return report_failure(context, spec::verb_name(plan.verb), call.message, call.suggestion,
                          call.exit_code, call.request_sent, true);
  }
  write_payload(context, call.result, spec::verb_name(plan.verb), true);
  return 0;
}

}  // namespace app
}  // namespace cli
}  // namespace gda