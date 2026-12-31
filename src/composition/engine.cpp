#include "composition/engine.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "composition/godot_action_catalog.hpp"
#include "composition/godot_internal.hpp"
#include "composition/lifecycle.hpp"
#include "composition/managed.hpp"
#include "composition/operation_chain.hpp"
#include "composition/program_runner.hpp"
#include "composition/reflection.hpp"
#include "composition/scripting.hpp"
#include "core/export_guard.hpp"
#include "core/observability/operation_log.hpp"
#include "runtime/runtime_ops.hpp"

namespace game_develop_autopilot::composition {
namespace {

using Json = util::JsonValue;
using runner::ActionExecutor;
using runner::RunOptions;
using runner::StepOutcome;

Json internal_step(std::string verb, std::string dimension, std::string target, bool confirm = false) {
  Json step(Json::object_tag);
  step["verb"] = Json(std::move(verb));
  Json ref(Json::object_tag);
  ref["dimension"] = Json(std::move(dimension));
  ref["value"] = Json(std::move(target));
  step["ref"] = std::move(ref);
  if (confirm) step["confirm"] = Json(true);
  return step;
}

const Json *field(const Json &object, const char *key) { return object.Find(key); }

std::string text_field(const Json &object, const char *key) {
  const Json *value = field(object, key);
  return value && value->IsString() ? value->GetString() : std::string();
}

}  // namespace

util::JsonValue execute(const util::JsonValue &program) {
  actions::Catalog catalog;
  std::string catalog_error;
  if (!actions::parse_catalog(godot_action_catalog("godot-editor"), catalog, catalog_error)) {
    Json invalid(Json::object_tag);
    invalid["ok"] = Json(false);
    invalid["status"] = Json("error");
    invalid["error_code"] = Json(23);
    invalid["error"] = Json(catalog_error);
    invalid["results"] = Json(Json::array_tag);
    return invalid;
  }
  const auto *display = godot::DisplayServer::get_singleton();
  const bool headless = display && display->get_name() == "headless";
  std::vector<godot::Variant> keep_alive;
  OperationChain chain;
  const ActionExecutor executor = [&](const std::string &action, const std::string &dimension,
                                      const std::string &target, const Json &args,
                                      const std::vector<std::string> &flags) -> StepOutcome {
    const auto started = std::chrono::steady_clock::now();
    Json result(Json::object_tag);
    const char *capability = "godot";
    Json step;
    if (action == "NodeRead" && dimension == "node_property") {
      step = internal_step("get", "scene", target);
      Json member(Json::object_tag);
      member["kind"] = Json("property");
      member["name"] = Json(text_field(args, "property"));
      step["member"] = std::move(member);
      capability = "reflection";
      result = reflect(step, keep_alive);
    } else if (action == "NodeWrite" && dimension == "node_property") {
      step = internal_step("set", "scene", target);
      Json member(Json::object_tag);
      member["kind"] = Json("property");
      member["name"] = Json(text_field(args, "property"));
      step["member"] = std::move(member);
      step["value"] = field(args, "value") != nullptr ? *field(args, "value") : Json();
      capability = "reflection";
      result = reflect(step, keep_alive);
    } else if (action == "NodeRead" && dimension == "node_tree") {
      step = internal_step("tree", "scene", target.empty() ? "." : target);
      step["call_args"] = args;
      capability = "lifecycle";
      result = lifecycle(step);
    } else if (action == "ResourceQuery" && dimension == "resource") {
      step = internal_step("get", "resource", target);
      capability = "reflection";
      result = reflect(step, keep_alive);
    } else if (action == "ResourceSave" && dimension == "resource") {
      step = internal_step("file", "resource", target, true);
      step["call_args"] = args;
      capability = "scripting";
      result = scripting(step);
    } else if (action == "ClassInspect" && dimension == "class_member") {
      step = internal_step("get", "class", target);
      Json member(Json::object_tag);
      member["kind"] = Json("property");
      member["name"] = Json(text_field(args, "member"));
      step["member"] = std::move(member);
      capability = "reflection";
      result = reflect(step, keep_alive);
    } else if (action == "SignalConnect" && dimension == "signal") {
      step = internal_step("signal", "scene", target);
      Json member(Json::object_tag);
      member["kind"] = Json("signal");
      member["name"] = Json(text_field(args, "callable"));
      step["member"] = std::move(member);
      step["call_args"] = args;
      capability = "reflection";
      result = reflect(step, keep_alive);
    } else if (action == "RuntimeInput" && dimension == "runtime_input") {
      step = internal_step("exec", "runtime", "1", true);
      Json call_args = args;
      call_args["op"] = Json("input");
      step["call_args"] = std::move(call_args);
      capability = "runtime";
      result = runtime(step);
    } else if (action == "ScriptEval" && dimension == "script") {
      step = internal_step("exec", "scene", target.empty() ? "." : target, true);
      step["call_args"] = args;
      capability = "scripting";
      result = scripting(step);
    } else if (action == "EditorLogQuery" && dimension == "editor_log") {
      step = internal_step("exec", "runtime", "1", true);
      Json call_args(Json::object_tag);
      call_args["op"] = Json("log");
      if (const Json *severity = field(args, "severity")) call_args["severity"] = *severity;
      step["call_args"] = std::move(call_args);
      capability = "runtime";
      result = runtime(step);
    } else {
      return StepOutcome{21, "unsupported action or dimension", Json(Json::object_tag)};
    }
    chain.append(action);
    const Json *ok_value = field(result, "ok");
    const bool ok = ok_value && ok_value->IsBool() && ok_value->GetBool();
    Json data(Json::object_tag);
    data["action"] = Json(action);
    data["dimension"] = Json(dimension);
    data["target"] = Json(operation_truncate_utf8(target, 256));
    data["capability"] = Json(capability);
    data["safety"] = Json(ok ? "confirmed" : "error");
    data["headless"] = Json(headless);
    data["ok"] = Json(ok);
    data["result_bytes"] = Json(static_cast<std::int64_t>(result.MeasureDump().size));
    if (!ok) {
      if (const Json *error = field(result, "error"); error && error->IsString()) {
        data["error"] = Json(operation_truncate_utf8(error->GetString(), 512));
      }
    }
    Json chain_array(Json::array_tag);
    for (const auto &entry : chain.entries()) chain_array.PushBack(Json(entry));
    data["chain"] = std::move(chain_array);
    const std::int64_t elapsed_ms = static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count());
    OperationEvent event;
    event.severity = ok ? LogSeverity::Info : LogSeverity::Error;
    event.category = OperationCategory::Operation;
    event.type = "operation.step";
    event.source = "composition";
    event.message = action + " --" + dimension + " -> " + (ok ? "ok" : "error");
    event.duration_ms = elapsed_ms;
    event.data = std::move(data);
    OperationLog::instance().write(std::move(event));
    if (!ok) {
      const std::string message = text_field(result, "error");
      return StepOutcome{1, message.empty() ? "step execution failed" : message,
                         Json(Json::object_tag)};
    }
    Json outcome(Json::object_tag);
    if (const Json *value = field(result, "value")) outcome["value"] = *value;
    else outcome["result"] = result;
    return StepOutcome{0, std::string(), std::move(outcome)};
  };
  RunOptions options;
  options.catalog = &catalog;
  options.traceparent = "";
  options.exporting = ExportGuard::is_exporting();
  const runner::RunResult outcome = runner::run(program, options, executor);
  Json response(Json::object_tag);
  response["ok"] = Json(outcome.error_code == 0);
  response["status"] = Json(outcome.status);
  response["error_code"] = Json(outcome.error_code);
  response["completed_steps"] = Json(static_cast<std::int64_t>(outcome.completed_steps));
  response["results"] = outcome.results;
  if (!outcome.error_message.empty()) response["error"] = Json(outcome.error_message);
  return response;
}

}
