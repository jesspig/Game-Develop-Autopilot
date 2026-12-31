#pragma once

#include <cstddef>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "composition/action_protocol.hpp"
#include "composition/program_step.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot::composition::runner {

using Json = util::JsonValue;

constexpr std::size_t kMaxProgramBytes = 4 * 1024 * 1024;
constexpr std::size_t kMaxSteps = 1024;
constexpr std::size_t kMaxDepth = 64;
constexpr std::size_t kMaxAliases = 1024;

struct RunOptions {
  const actions::Catalog *catalog = nullptr;
  std::string traceparent;
  bool exporting = false;
  std::size_t max_bytes = kMaxProgramBytes;
};

struct StepOutcome {
  int error_code = 0;
  std::string error_message;
  Json data{Json::object_tag};
};

struct RunResult {
  int error_code = 0;
  std::string status = "ok";
  std::string error_message;
  std::size_t completed_steps = 0;
  Json results{Json::array_tag};
  Json data_by_alias{Json::object_tag};
};

using ActionExecutor = std::function<StepOutcome(
    const std::string &action, const std::string &dimension,
    const std::string &target, const Json &args,
    const std::vector<std::string> &flags)>;

inline bool within_depth(const Json &value, std::size_t depth) {
  if (depth > kMaxDepth) return false;
  if (value.IsObject()) {
    for (const auto &entry : value.GetObject()) {
      if (!within_depth(entry.second, depth + 1)) return false;
    }
  } else if (value.IsArray()) {
    for (const Json &item : value.GetArray()) {
      if (!within_depth(item, depth + 1)) return false;
    }
  }
  return true;
}

inline RunResult reject(int code, const std::string &message) {
  RunResult result;
  result.error_code = code;
  result.status = code == 13 ? "needs_confirmation" : "error";
  result.error_message = message;
  return result;
}

inline RunResult run(const Json &program, const RunOptions &options,
                     const ActionExecutor &executor) {
  if (options.catalog == nullptr) {
    return reject(24, "action catalog is unavailable");
  }
  const auto bytes = program.MeasureDump().size;
  if (bytes > options.max_bytes) {
    return reject(23, "program exceeds byte limit");
  }
  program::ParsedProgram parsed;
  std::string error;
  const int syntax = program::parse_program(program, parsed, error);
  if (syntax != 0) return reject(syntax, error);

  const actions::Catalog &catalog = *options.catalog;
  std::vector<actions::Binding> bindings;
  bindings.reserve(parsed.steps.size());
  for (const Json &step : parsed.root.steps) {
    actions::Binding binding;
    const int code = actions::validate_step(catalog, catalog.backend, step, binding, error);
    if (code != 0) return reject(code, error);
    bindings.push_back(binding);
  }
  if (options.exporting) {
    for (const actions::Binding &binding : bindings) {
      if (!binding.action->read_only) {
        return reject(11, "export in progress");
      }
    }
  }
  for (std::size_t index = 0; index < parsed.root.steps.size(); ++index) {
    if (actions::needs_confirmation(catalog, bindings[index]) &&
        !actions::step_confirm_granted(parsed.root.steps[index])) {
      return reject(13, "step " + std::to_string(index) + " requires confirmation");
    }
  }
  for (const program::ProgramStep &step : parsed.steps) {
    if (!within_depth(step.args, 1)) {
      return reject(23, "args nesting exceeds limit");
    }
  }
  if (parsed.root.memory.size() + parsed.steps.size() > kMaxAliases) {
    return reject(23, "program exceeds alias limit");
  }
  if (!executor) {
    return reject(1, "action executor is unavailable");
  }
  RunResult result;
  for (std::size_t index = 0; index < parsed.steps.size(); ++index) {
    const program::ProgramStep &step = parsed.steps[index];
    const actions::Binding &binding = bindings[index];
    Json envelope(Json::object_tag);
    envelope["status"] = Json("ok");
    envelope["step_index"] = Json(static_cast<std::int64_t>(index));
    envelope["backend"] = Json(catalog.backend);
    envelope["action"] = Json(step.action);
    envelope["dimension"] = Json(binding.dimension->name);
    if (!step.as_name.empty()) envelope["as"] = Json(step.as_name);
    Json trace(Json::object_tag);
    trace["traceparent"] = Json(options.traceparent);
    envelope["trace"] = std::move(trace);
    const StepOutcome outcome = executor(step.action, binding.dimension->name,
                                         step.target, step.args, step.flags);
    if (outcome.error_code != 0) {
      envelope["status"] = Json("error");
      envelope["error_code"] = Json(outcome.error_code);
      const std::string message = outcome.error_message.empty()
                                      ? "step execution failed"
                                      : outcome.error_message;
      envelope["error_message"] = Json(message);
      envelope["completed_steps"] = Json(static_cast<std::int64_t>(index));
      result.results.PushBack(std::move(envelope));
      result.error_code = outcome.error_code;
      result.status = "error";
      result.error_message = "step " + std::to_string(index) + ": " + message;
      result.completed_steps = index;
      return result;
    }
    if (!outcome.data.IsObject()) {
      envelope["status"] = Json("error");
      envelope["error_code"] = Json(23);
      envelope["error_message"] = Json("step result data must be an object");
      envelope["completed_steps"] = Json(static_cast<std::int64_t>(index));
      result.results.PushBack(std::move(envelope));
      result.error_code = 23;
      result.status = "error";
      result.error_message = "step " + std::to_string(index) + ": result data must be an object";
      result.completed_steps = index;
      return result;
    }
    envelope["data"] = outcome.data;
    envelope["completed_steps"] = Json(static_cast<std::int64_t>(index + 1));
    if (!step.as_name.empty()) result.data_by_alias[step.as_name] = outcome.data;
    result.results.PushBack(std::move(envelope));
    result.completed_steps = index + 1;
  }
  return result;
}

} // namespace game_develop_autopilot::composition::runner
