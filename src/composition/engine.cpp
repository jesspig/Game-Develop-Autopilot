#include "composition/engine.hpp"

#include <chrono>
#include <cstdint>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <string>
#include <vector>

#include "composition/grammar.hpp"
#include "composition/lifecycle.hpp"
#include "composition/managed.hpp"
#include "runtime/runtime_ops.hpp"
#include "composition/program.hpp"
#include "composition/reflection.hpp"
#include "composition/scripting.hpp"
#include "core/export_guard.hpp"
#include "core/observability/operation_log.hpp"

namespace game_develop_autopilot::composition {

util::JsonValue execute(const util::JsonValue &program) {
  using Json = util::JsonValue;
  using Verb = gda::composition::Verb;
  using Clock = std::chrono::steady_clock;
  std::vector<godot::Variant> keep_alive;
  Json::Array chain;
  const auto *display = godot::DisplayServer::get_singleton();
  const bool headless = display && display->get_name() == "headless";
  return run_program(program, [&](const Json &step) -> Json {
    const auto started = Clock::now();
    const auto &name = step.At("verb").GetString();
    const auto &dimension = step.At("ref").At("dimension").GetString();
    const auto &rule = *gda::composition::find_rule(name);
    Json result;
    const char *capability = nullptr;
    if (ExportGuard::is_exporting()) {
      result = Json::Object{{"ok", false}, {"error", "export in progress"}};
    } else if (dimension == "managed") {
      capability = "managed";
      result = managed(step, keep_alive);
    } else if (dimension == "runtime") {
      capability = "runtime";
      result = runtime(step);
    } else {
      switch (rule.verb) {
      case Verb::kGet:
      case Verb::kSet:
      case Verb::kList:
      case Verb::kCall:
      case Verb::kSignal:
        capability = "reflection";
        result = reflect(step, keep_alive);
        break;
      case Verb::kWatch:
      case Verb::kFile:
      case Verb::kExec:
        capability = "scripting";
        result = scripting(step);
        break;
      case Verb::kCreate:
      case Verb::kDelete:
      case Verb::kTree:
      case Verb::kSave:
      case Verb::kResource:
      case Verb::kTxn:
        capability = "lifecycle";
        result = lifecycle(step);
        break;
      }
    }
    const bool did_append = chain.size() < 32;
    if (did_append) {
      chain.emplace_back(name);
    }
    const auto *ok_value = result.Find("ok");
    const bool ok = ok_value && ok_value->IsBool() && ok_value->GetBool();
    Json data(Json::object_tag);
    data["verb"] = name;
    data["locator"] = dimension;
    if (const auto *target = step.At("ref").Find("value");
        target && target->IsString()) {
      data["target"] = operation_truncate_utf8(target->GetString(), 256);
    }
    if (const auto *member = step.Find("member"); member && member->IsObject()) {
      if (const auto *kind = member->Find("kind"); kind && kind->IsString()) {
        data["member_kind"] = *kind;
      }
      if (const auto *member_name = member->Find("name");
          member_name && member_name->IsString()) {
        data["member_name"] =
            operation_truncate_utf8(member_name->GetString(), 128);
      }
    }
    data["capability"] = capability ? capability : "unknown";
    data["safety"] = rule.requires_confirmation(dimension) ? "confirmed"
                                                            : "read";
    data["headless"] = headless;
    data["ok"] = ok;
    data["result_bytes"] =
        static_cast<std::int64_t>(result.MeasureDump().size);
    if (!ok) {
      if (const auto *error = result.Find("error");
          error && error->IsString()) {
        data["error"] = operation_truncate_utf8(error->GetString(), 512);
      }
      if (const auto *code = result.Find("code"); code && code->IsString()) {
        data["error_code"] = code->GetString();
      }
    }
    if (!chain.empty()) {
      Json chain_array(Json::array_tag);
      for (const auto &entry : chain) {
        chain_array.PushBack(entry);
      }
      data["chain"] = std::move(chain_array);
    }
    const std::int64_t elapsed_ms = static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() -
                                                                started)
            .count());
    OperationEvent event;
    event.severity = ok ? LogSeverity::Info : LogSeverity::Error;
    event.category = OperationCategory::Operation;
    event.type = "operation.step";
    event.source = "composition";
    event.message = name + " --" + dimension + " -> " + (ok ? "ok" : "error");
    event.duration_ms = elapsed_ms;
    event.data = std::move(data);
  OperationLog::instance().write(std::move(event));
    return result;
  });
}

} // namespace game_develop_autopilot::composition
