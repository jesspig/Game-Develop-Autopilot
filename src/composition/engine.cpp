#include "composition/engine.hpp"

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/variant/variant.hpp>
#include <vector>

#include "composition/grammar.hpp"
#include "composition/lifecycle.hpp"
#include "composition/managed.hpp"
#include "runtime/runtime_ops.hpp"
#include "composition/program.hpp"
#include "composition/reflection.hpp"
#include "composition/scripting.hpp"
#include "core/export_guard.hpp"
#include "core/observability/monitor.hpp"

namespace game_develop_autopilot::composition {

util::JsonValue execute(const util::JsonValue &program) {
  using Json = util::JsonValue;
  using Verb = gda::composition::Verb;
  std::vector<godot::Variant> keep_alive;
  Json::Array chain;
  const auto *display = godot::DisplayServer::get_singleton();
  const bool headless = display && display->get_name() == "headless";
  return run_program(program, [&](const Json &step) -> Json {
    if (ExportGuard::is_exporting()) {
      return Json::Object{{"ok", false}, {"error", "export in progress"}};
    }
    const auto &name = step.At("verb").GetString();
    const auto &dimension = step.At("ref").At("dimension").GetString();
    const auto &rule = *gda::composition::find_rule(name);
    Json result;
    const char *capability = nullptr;
    if (dimension == "managed") {
      capability = "managed";
      result = managed(step, keep_alive);
    } else if (dimension == "runtime") {
      capability = "runtime";
      result = runtime(step);
    } else switch (rule.verb) {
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
    Json attrs(Json::Object{{"verb", name}, {"locator", dimension}, {"capability", capability},
                            {"safety", rule.requires_confirmation(dimension) ? "confirmed" : "read"},
                            {"headless", headless}});
    if (chain.size() < 32) {
      chain.emplace_back(name);
      attrs["chain"] = chain;
    }
    TraceEvent event;
    event.name = name;
    event.ok = result.At("ok").GetBool();
    event.attrs = attrs.Dump();
    monitor::emit(std::move(event));
    return result;
  });
}

} // namespace game_develop_autopilot::composition