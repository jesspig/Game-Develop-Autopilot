#pragma once

#include <cstddef>
#include <functional>
#include <map>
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

struct ReferenceTable {
  std::map<std::string, Json> data;
  std::map<std::string, std::string> memory;
  std::map<std::string, std::size_t> depth;
};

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

inline bool is_ref_object(const Json &value, std::string &alias) {
  if (!value.IsObject() || value.Size() != 1) return false;
  const Json *ref = value.Find("$ref");
  if (ref == nullptr || !ref->IsString()) return false;
  alias = ref->GetString();
  return true;
}

inline int resolve_args_refs(const Json &value, const ReferenceTable &table,
                             std::size_t chain_depth, Json &out) {
  if (chain_depth > kMaxDepth) return 9;
  std::string alias;
  if (is_ref_object(value, alias)) {
    const auto data_it = table.data.find(alias);
    if (data_it != table.data.end()) {
      const auto depth_it = table.depth.find(alias);
      const std::size_t alias_depth = depth_it == table.depth.end() ? 1 : depth_it->second;
      if (alias_depth + chain_depth > kMaxDepth) return 9;
      return resolve_args_refs(data_it->second, table, chain_depth + 1, out);
    }
    const auto memory_it = table.memory.find(alias);
    if (memory_it == table.memory.end()) return 9;
    const auto depth_it = table.depth.find(alias);
    const std::size_t alias_depth = depth_it == table.depth.end() ? 1 : depth_it->second;
    if (alias_depth + chain_depth > kMaxDepth) return 9;
    out = Json(memory_it->second);
    return 0;
  }
  if (value.IsObject()) {
    Json object(Json::object_tag);
    for (const auto &entry : value.GetObject()) {
      Json resolved;
      const int code = resolve_args_refs(entry.second, table, chain_depth + 1, resolved);
      if (code != 0) return code;
      object[entry.first] = std::move(resolved);
    }
    out = std::move(object);
    return 0;
  }
  if (value.IsArray()) {
    Json array(Json::array_tag);
    for (const Json &item : value.GetArray()) {
      Json resolved;
      const int code = resolve_args_refs(item, table, chain_depth + 1, resolved);
      if (code != 0) return code;
      array.PushBack(std::move(resolved));
    }
    out = std::move(array);
    return 0;
  }
  out = value;
  return 0;
}

inline int register_memory(ReferenceTable &table,
                           const std::vector<program::MemoryBinding> &memory,
                           std::string &error) {
  for (const program::MemoryBinding &entry : memory) {
    if (table.memory.count(entry.as_name) != 0) continue;
    const auto from = table.data.find(entry.from);
    if (from == table.data.end()) continue;
    const Json *handle = from->second.Find("handle");
    if (handle == nullptr || !handle->IsString()) {
      error = "memory source " + entry.from + " has no string handle";
      return 23;
    }
    table.memory[entry.as_name] = handle->GetString();
    const auto depth = table.depth.find(entry.from);
    table.depth[entry.as_name] = (depth == table.depth.end() ? 1 : depth->second) + 1;
  }
  return 0;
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
    const std::string action_name = step.At("action").GetString();
    const Json *dimension = step.Find("dimension");
    const int code = actions::resolve_binding(catalog, catalog.backend, action_name,
                                              dimension == nullptr ? std::string()
                                                                   : dimension->GetString(),
                                              binding, error);
    if (code != 0) return reject(code, error);
    const Json *target = step.Find("target");
    if (binding.dimension->target_required &&
        (target == nullptr || !target->IsString() || target->GetString().empty())) {
      return reject(23, "target is required for dimension " + binding.dimension->name);
    }
    if (target != nullptr &&
        (!target->IsString() || target->GetString().size() > 1024)) {
      return reject(23, "target must be a string of at most 1024 characters");
    }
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
  ReferenceTable table;
  const auto fail_at = [&](std::size_t index, const program::ProgramStep &step,
                           const actions::Binding &binding, int code,
                           const std::string &message) {
    Json envelope(Json::object_tag);
    envelope["status"] = Json("error");
    envelope["step_index"] = Json(static_cast<std::int64_t>(index));
    envelope["backend"] = Json(catalog.backend);
    envelope["action"] = Json(step.action);
    envelope["dimension"] = Json(binding.dimension->name);
    if (!step.as_name.empty()) envelope["as"] = Json(step.as_name);
    Json trace(Json::object_tag);
    trace["traceparent"] = Json(options.traceparent);
    envelope["trace"] = std::move(trace);
    envelope["error_code"] = Json(code);
    envelope["error_message"] = Json(message);
    envelope["completed_steps"] = Json(static_cast<std::int64_t>(index));
    result.results.PushBack(std::move(envelope));
    result.error_code = code;
    result.status = "error";
    result.error_message = "step " + std::to_string(index) + ": " + message;
    result.completed_steps = index;
    return result;
  };
  for (std::size_t index = 0; index < parsed.steps.size(); ++index) {
    const program::ProgramStep &step = parsed.steps[index];
    const actions::Binding &binding = bindings[index];
    const int memory_code = register_memory(table, parsed.root.memory, error);
    if (memory_code != 0) return fail_at(index, step, binding, memory_code, error);
    Json resolved_args;
    const int ref_code = resolve_args_refs(step.args, table, 0, resolved_args);
    if (ref_code != 0) {
      return fail_at(index, step, binding, ref_code, "unresolved or cyclic $ref");
    }
    Json schema;
    if (!actions::merged_schema(binding.action->input_schema,
                                binding.dimension->input_schema, schema, error) ||
        !actions::validate_args(schema, resolved_args, error)) {
      return fail_at(index, step, binding, 23, error);
    }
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
                                         step.target, resolved_args, step.flags);
    if (outcome.error_code != 0) {
      const std::string message = outcome.error_message.empty()
                                      ? "step execution failed"
                                      : outcome.error_message;
      return fail_at(index, step, binding, outcome.error_code, message);
    }
    if (!outcome.data.IsObject()) {
      return fail_at(index, step, binding, 23, "step result data must be an object");
    }
    bool needs_handle = false;
    for (const program::MemoryBinding &entry : parsed.root.memory) {
      if (entry.from == step.as_name) needs_handle = true;
    }
    if (needs_handle) {
      const Json *handle = outcome.data.Find("handle");
      if (handle == nullptr || !handle->IsString()) {
        return fail_at(index, step, binding, 23, "memory source has no string handle");
      }
    }
    envelope["data"] = outcome.data;
    envelope["completed_steps"] = Json(static_cast<std::int64_t>(index + 1));
    if (!step.as_name.empty()) {
      result.data_by_alias[step.as_name] = outcome.data;
      table.data[step.as_name] = outcome.data;
      table.depth[step.as_name] = 1;
    }
    result.results.PushBack(std::move(envelope));
    result.completed_steps = index + 1;
  }
  return result;
}

} // namespace game_develop_autopilot::composition::runner
