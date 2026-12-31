#include "runtime/runtime_ops.hpp"
#include "runtime/debugger_ops.hpp"
#include "runtime/gda_protocol.hpp"
#include "composition/godot_internal.hpp"
#include "core/config.hpp"
#include "core/export_guard.hpp"
#include <charconv>

namespace game_develop_autopilot::composition {
namespace {
using Json = util::JsonValue;

Json failure(const std::string &message) {
  return Json::Object{{"ok", false}, {"error", message}};
}

Json local_operation(const std::string &op, int32_t id, Json params) {
  if (!runtime_ops::on_editor_main_thread()) return failure("editor main thread required");
  Json result;
  if (op == "breakpoints") {
    params["session_id"] = Json(id);
    result = debugger_ops::handle_debugger_breakpoints(params);
  } else if (op == "session") {
    result = debugger_ops::handle_debugger_get_session_info(params);
  } else {
    const auto *source = params.Find("source");
    if (source && (!source->IsString() || (source->GetString() != "plugin" && source->GetString() != "editor")))
      return failure("use get_output for game logs");
    const auto *limit = params.Find("limit");
    if (limit && (!limit->IsInt() || limit->GetInt() < 1 || limit->GetInt() > 1000))
      return failure("log limit must be an integer from 1 to 1000");
    params["action"] = Json("log");
    result = debugger_ops::handle_debugger_stream(params);
  }
  if (result.Contains("error")) {
    result["ok"] = Json(false);
    return result;
  }
  result["pending"] = Json(false);
  return Json::Object{{"ok", true}, {"value", std::move(result)}};
}

} // namespace

util::JsonValue runtime(const util::JsonValue &step) {
  if (ExportGuard::is_exporting()) return failure("editor is exporting");
  const auto &verb = step.At("verb").GetString();
  const auto &ref = step.At("ref");
  const auto &text = ref.At("value").GetString();
  if (ref.At("dimension").GetString() != "runtime" ||
      !godot_internal::contains({"get", "set", "call", "exec"}, verb) ||
      !godot_internal::valid_id<std::int64_t>(text, verb == "get" ? 1 : 0))
    return failure("invalid runtime target");
  int64_t id = 0;
  std::from_chars(text.data(), text.data() + text.size(), id);
  const auto *args = step.Find("call_args");
  Json result;
  if (verb == "get") {
    if (args && !args->IsNull()) return failure("get requires a positive request id only");
    result = runtime_ops::poll_response(id);
  } else {
    const auto *confirm = step.Find("confirm");
    if (!confirm || !confirm->IsBool() || !confirm->GetBool()) return failure("confirm required");
    if (!args || !args->IsObject()) return failure("invalid runtime arguments");
    Json params = *args;
    std::string op = "eval";
    if (const auto *name = params.Find("op")) {
      if (!name->IsString()) return failure("runtime op must be a string");
      op = name->GetString();
      params.GetObject().erase("op");
    }
    if (godot_internal::contains(godot_internal::local_debug_operations, op))
      return local_operation(op, static_cast<int32_t>(id), std::move(params));
    if (!godot_internal::contains(godot_internal::runtime_operations, op))
      return failure("unsupported runtime operation");
    int64_t timeout = GDA_DEFAULT_TIMEOUT_MS;
    if (const auto *value = params.Find("timeout_ms")) {
      if (!value->IsInt() || value->GetInt() <= 0 || value->GetInt() > GDA_MAX_GAME_OP_TIMEOUT_MS)
        return failure("invalid runtime timeout_ms");
      timeout = value->GetInt();
    }
    if (auto *code = params.Find("code")) {
      if (op != GDA_OP_EVAL || !code->IsString() || code->GetString().empty() ||
          params.Contains("source_code") || params.Contains("action"))
        return failure("code requires an eval script without action or source_code");
      params["source_code"] = *code;
      params.GetObject().erase("code");
      params["action"] = Json("script");
    }
    const auto *action = params.Find("action");
    if (op == GDA_OP_EVAL && (!action || !action->IsString())) return failure("runtime eval requires code or action");
    const bool script = op == GDA_OP_EVAL && action->GetString() == "script";
    result = runtime_ops::handle_gda_send(op, params, timeout, script, true, static_cast<int32_t>(id));
  }
  if (result.Contains("error")) {
    result["ok"] = Json(false);
    return result;
  }
  result.GetObject().erase("ok");
  return Json::Object{{"ok", true}, {"value", std::move(result)}};
}

} // namespace game_develop_autopilot::composition
