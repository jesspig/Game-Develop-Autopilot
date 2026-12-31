#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "model/json_value.hpp"
#include "services/target/instance_registry.hpp"

namespace gda {
namespace cli {
namespace app {
namespace universal {
namespace target = gda::cli::services::target;

enum class ExitState {
  kSuccess = 0,
  kToolFailure = 1,
  kTransportFailure = 2,
  kUsageError = 3,
  kConfirmationRequired = 4,
  kInterrupted = 130,
};

struct DiscoveryFailure {
  int error_code = 0;
  int exit_code = 2;
  std::string message;
  std::string suggestion;
  std::string field_path;
  int step = 0;
};

inline std::string format_diagnostic(const DiscoveryFailure& failure) {
  using target::escape_json;
  return "{\"error_code\":" + std::to_string(failure.error_code) +
         ",\"exit_code\":" + std::to_string(failure.exit_code) +
         ",\"step\":" + std::to_string(failure.step) +
         ",\"field_path\":\"" + escape_json(target::redact_value(failure.field_path)) +
         "\",\"message\":\"" + escape_json(target::redact_value(failure.message)) +
         "\",\"suggestion\":\"" + escape_json(target::redact_value(failure.suggestion)) + "\"}";
}

inline std::string failure_diagnostic(int error_code, int exit_code, std::string_view message,
                                      std::string_view suggestion, std::string_view field_path = "",
                                      int step = 0) {
  DiscoveryFailure failure;
  failure.error_code = error_code;
  failure.exit_code = exit_code;
  failure.message = std::string(message);
  failure.suggestion = std::string(suggestion);
  failure.field_path = std::string(field_path);
  failure.step = step;
  return format_diagnostic(failure);
}

enum class SelectionKind { kOk, kAmbiguousBackend, kInvalid, kNotFound };

struct SelectionResult {
  SelectionKind kind = SelectionKind::kNotFound;
  std::vector<target::InstanceRegistration> matched;
  DiscoveryFailure failure;
};

inline SelectionResult select_instance(const std::vector<target::InstanceRegistration>& records,
                                       std::string_view instance, std::string_view backend) {
  SelectionResult result;
  if (!instance.empty() && !target::valid_instance_id(instance)) {
    result.kind = SelectionKind::kInvalid;
    result.failure = {8, static_cast<int>(ExitState::kTransportFailure), "invalid --instance",
                      "select a registered instance_id", "instance", 1};
    return result;
  }
  if (!backend.empty() && !target::valid_backend(backend)) {
    result.kind = SelectionKind::kInvalid;
    result.failure = {8, static_cast<int>(ExitState::kTransportFailure), "invalid --backend",
                      "run gda discover --instances to see registered backends", "backend", 1};
    return result;
  }
  for (const target::InstanceRegistration& record : records) {
    if (!target::valid_registration(record)) {
      result.kind = SelectionKind::kInvalid;
      result.failure = {8, static_cast<int>(ExitState::kTransportFailure), "invalid instance registration",
                        "re-register the instance with a loopback address", "instances", 1};
      return result;
    }
  }
  for (const target::InstanceRegistration& record : records) {
    if (record.stale) continue;
    if (!instance.empty() && record.instance_id != instance) continue;
    if (!backend.empty() && record.backend != backend) continue;
    result.matched.push_back(record);
  }
  if (result.matched.empty()) {
    result.kind = SelectionKind::kNotFound;
    result.failure = {8, static_cast<int>(ExitState::kTransportFailure), "no matching live instance registered",
                      "run gda discover --instances or register an instance", "instance", 1};
    return result;
  }
  std::string_view first_backend = result.matched.front().backend;
  for (const target::InstanceRegistration& record : result.matched) {
    if (record.backend != first_backend) {
      result.kind = SelectionKind::kAmbiguousBackend;
      result.matched.clear();
      result.failure = {8, static_cast<int>(ExitState::kTransportFailure),
                        "multiple backends registered; select one with --backend",
                        "pass --backend <name> and --instance <id>", "backend", 1};
      return result;
    }
  }
  result.kind = SelectionKind::kOk;
  return result;
}

inline bool validate_catalog_generation(const model::JsonValue& catalog, std::string_view instance_id,
                                        DiscoveryFailure& failure) {
  using target::member;
  if (!catalog.is_object()) {
    failure = {23, static_cast<int>(ExitState::kUsageError), "invalid action catalog",
               "rerun the three-stage discovery", "catalog", 2};
    return false;
  }
  const model::JsonValue* version = member(catalog, "protocol_version");
  if (version == nullptr || !version->is_number() || version->as_number() != 1) {
    failure = {24, static_cast<int>(ExitState::kTransportFailure), "catalog protocol version mismatch",
               "rerun the three-stage discovery", "protocol_version", 2};
    return false;
  }
  if (instance_id.empty() || target::string_field(catalog, "instance_id") != instance_id) {
    failure = {24, static_cast<int>(ExitState::kTransportFailure), "catalog instance_id mismatch",
               "rerun the three-stage discovery", "instance_id", 2};
    return false;
  }
  return true;
}

inline bool action_needs_confirmation(const model::JsonValue& action,
                                      std::string_view confirmation_default) {
  const model::JsonValue* override = target::member(action, "confirmation");
  const std::string chosen = override != nullptr && override->is_string() && !override->as_string().empty()
                                 ? override->as_string()
                                 : std::string(confirmation_default);
  return chosen == "required";
}

inline model::JsonValue render_top_help() {
  using model::JsonValue;
  JsonValue out = JsonValue::object();
  out.set("usage", JsonValue::string("gda --backend <name> --instance <id> <action> [options]"));
  auto stages = JsonValue::array();
  for (const char* stage : {"1 select backend and instance", "2 discover action catalog",
                            "3 validate and invoke with program.run"}) {
    stages.push(JsonValue::string(stage));
  }
  out.set("stages", std::move(stages));
  auto entry = JsonValue::object();
  entry.set("--backend", JsonValue::string("select backend identifier explicitly"));
  entry.set("--instance", JsonValue::string("select instance_id from the local registry"));
  entry.set("commands --format json", JsonValue::string("discover the current action catalog as JSON"));
  entry.set("<action> --help", JsonValue::string("show dimensions, input_schema and confirmation rule"));
  out.set("entry", std::move(entry));
  out.set("help", JsonValue::string("append --help at any point to see the next required input"));
  return out;
}

inline model::JsonValue render_commands_json(const model::JsonValue& catalog,
                                             std::string_view cli_version) {
  model::JsonValue out = catalog;
  if (!out.is_object()) out = model::JsonValue::object();
  out.set("cli_version", model::JsonValue::string(std::string(cli_version)));
  return out;
}

inline bool render_action_help(const model::JsonValue& catalog, std::string_view action,
                               model::JsonValue& out, std::string& error) {
  error.clear();
  out = model::JsonValue::object();
  const model::JsonValue* actions = target::member(catalog, "actions");
  if (actions == nullptr || !actions->is_array()) {
    error = "catalog has no actions array";
    return false;
  }
  const model::JsonValue* found = nullptr;
  for (const model::JsonValue& candidate : actions->items()) {
    const model::JsonValue* name = target::member(candidate, "name");
    if (name != nullptr && name->is_string() && name->as_string() == action) {
      found = &candidate;
      break;
    }
  }
  if (found == nullptr) {
    error = "unknown action: " + std::string(action);
    return false;
  }
  const std::string confirmation_default = target::string_field(catalog, "confirmation_default");
  out.set("action", model::JsonValue::string(std::string(action)));
  out.set("description", model::JsonValue::string(target::string_field(*found, "description")));
  out.set("confirmation", model::JsonValue::boolean(action_needs_confirmation(*found, confirmation_default)));
  auto next_required = model::JsonValue::array();
  if (action_needs_confirmation(*found, confirmation_default)) {
    next_required.push(model::JsonValue::string("--confirm"));
  }
  const model::JsonValue* schema = target::member(*found, "input_schema");
  out.set("input_schema", schema != nullptr ? *schema : model::JsonValue::object());
  auto dimensions = model::JsonValue::array();
  const model::JsonValue* listed = target::member(*found, "dimensions");
  if (listed != nullptr && listed->is_array()) {
    for (const model::JsonValue& dimension : listed->items()) {
      auto info = model::JsonValue::object();
      const std::string name = target::string_field(dimension, "name");
      const model::JsonValue* target_required = target::member(dimension, "target_required");
      info.set("name", model::JsonValue::string(name));
      info.set("description", model::JsonValue::string(target::string_field(dimension, "description")));
      info.set("target_required", model::JsonValue::boolean(target_required != nullptr &&
                                                            target_required->is_boolean() &&
                                                            target_required->as_boolean()));
      const model::JsonValue* dim_schema = target::member(dimension, "input_schema");
      info.set("input_schema", dim_schema != nullptr ? *dim_schema : model::JsonValue::object());
      dimensions.push(std::move(info));
      next_required.push(model::JsonValue::string("--" + name));
    }
  }
  out.set("next_required", std::move(next_required));
  out.set("dimensions", std::move(dimensions));
  return true;
}

inline bool valid_identifier(std::string_view text) {
  if (text.empty() || text.size() > 64) return false;
  const char first = text.front();
  if (!((first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z'))) return false;
  for (const char ch : text) {
    const bool ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                    (ch >= '0' && ch <= '9') || ch == '_' || ch == '.' || ch == '-';
    if (!ok) return false;
  }
  return true;
}

inline bool matches_schema(const model::JsonValue& schema, const model::JsonValue& value,
                           std::string& error) {
  if (const model::JsonValue* type = schema.find("type");
      type != nullptr && type->is_string()) {
    const std::string& name = type->as_string();
    bool ok = false;
    if (name == "string") ok = value.is_string();
    else if (name == "integer") ok = value.is_number() &&
        value.as_number() == static_cast<double>(static_cast<std::int64_t>(value.as_number()));
    else if (name == "number") ok = value.is_number();
    else if (name == "boolean") ok = value.is_boolean();
    else if (name == "object") ok = value.is_object();
    else if (name == "array") ok = value.is_array();
    else if (name == "null") ok = value.is_null();
    else ok = true;
    if (!ok) {
      error = "argument does not match schema type " + name;
      return false;
    }
  }
  if (const model::JsonValue* en = schema.find("enum"); en != nullptr && en->is_array()) {
    bool found = false;
    for (const model::JsonValue& candidate : en->items()) {
      if (candidate.dump_compact() == value.dump_compact()) {
        found = true;
        break;
      }
    }
    if (!found) {
      error = "argument is outside enum";
      return false;
    }
  }
  if (value.is_number()) {
    if (const auto* minimum = schema.find("minimum");
        minimum != nullptr && minimum->is_number() && value.as_number() < minimum->as_number()) {
      error = "argument below minimum";
      return false;
    }
    if (const auto* maximum = schema.find("maximum");
        maximum != nullptr && maximum->is_number() && value.as_number() > maximum->as_number()) {
      error = "argument above maximum";
      return false;
    }
  }
  if (value.is_string()) {
    if (const auto* minimum = schema.find("minLength"); minimum != nullptr && minimum->is_number() &&
        value.as_string().size() < static_cast<std::size_t>(minimum->as_number())) {
      error = "argument shorter than minLength";
      return false;
    }
    if (const auto* maximum = schema.find("maxLength"); maximum != nullptr && maximum->is_number() &&
        value.as_string().size() > static_cast<std::size_t>(maximum->as_number())) {
      error = "argument longer than maxLength";
      return false;
    }
  }
  if (value.is_object()) {
    const model::JsonValue* properties = schema.find("properties");
    const model::JsonValue* additional = schema.find("additionalProperties");
    const bool closed = additional != nullptr && additional->is_boolean() && !additional->as_boolean();
    for (const auto& entry : value.members()) {
      const model::JsonValue* definition = properties != nullptr && properties->is_object()
                                               ? properties->find(entry.first)
                                               : nullptr;
      if (definition == nullptr) {
        if (closed) {
          error = "unexpected argument: " + entry.first;
          return false;
        }
        continue;
      }
      if (!matches_schema(*definition, entry.second, error)) return false;
    }
    if (const model::JsonValue* required = schema.find("required");
        required != nullptr && required->is_array()) {
      for (const model::JsonValue& key : required->items()) {
        if (!key.is_string() || value.find(key.as_string()) == nullptr) {
          error = key.is_string() ? "missing required argument: " + key.as_string()
                                  : "invalid required entry";
          return false;
        }
      }
    }
  }
  if (value.is_array()) {
    if (const model::JsonValue* items = schema.find("items");
        items != nullptr && items->is_object()) {
      for (const model::JsonValue& item : value.items()) {
        if (!matches_schema(*items, item, error)) return false;
      }
    }
  }
  return true;
}

struct InvocationValidation {
  int error_code = 0;
  int exit_code = 0;
  std::string message;
  std::string suggestion = "run gda discover --format json";
  std::string dimension;
  bool needs_confirmation = false;
  model::JsonValue step = model::JsonValue::object();
};

inline InvocationValidation validate_invocation(const model::JsonValue& catalog,
                                                std::string_view action_name,
                                                std::string_view dimension_name,
                                                std::string_view target_value,
                                                const model::JsonValue& args,
                                                bool confirm) {
  InvocationValidation out;
  const model::JsonValue* actions = target::member(catalog, "actions");
  if (actions == nullptr || !actions->is_array()) {
    out.error_code = 23;
    out.exit_code = 3;
    out.message = "catalog has no actions array";
    return out;
  }
  const model::JsonValue* action = nullptr;
  for (const model::JsonValue& candidate : actions->items()) {
    const model::JsonValue* name = target::member(candidate, "name");
    if (name != nullptr && name->is_string() && name->as_string() == action_name) {
      action = &candidate;
      break;
    }
  }
  if (action == nullptr) {
    out.error_code = 21;
    out.exit_code = 3;
    out.message = "unknown action: " + std::string(action_name);
    return out;
  }
  const model::JsonValue* dimensions = target::member(*action, "dimensions");
  const model::JsonValue* chosen_dimension = nullptr;
  if (dimensions == nullptr || !dimensions->is_array() || dimensions->size() == 0) {
    out.error_code = 22;
    out.exit_code = 3;
    out.message = "action has no dimensions: " + std::string(action_name);
    return out;
  }
  if (!dimension_name.empty()) {
    for (const model::JsonValue& candidate : dimensions->items()) {
      const model::JsonValue* name = target::member(candidate, "name");
      if (name != nullptr && name->is_string() && name->as_string() == dimension_name) {
        chosen_dimension = &candidate;
        break;
      }
    }
    if (chosen_dimension == nullptr) {
      out.error_code = 22;
      out.exit_code = 3;
      out.message = "unknown dimension: " + std::string(dimension_name);
      return out;
    }
  } else {
    const std::string default_dimension = target::string_field(*action, "default_dimension");
    if (!default_dimension.empty()) {
      for (const model::JsonValue& candidate : dimensions->items()) {
        const model::JsonValue* name = target::member(candidate, "name");
        if (name != nullptr && name->is_string() && name->as_string() == default_dimension) {
          chosen_dimension = &candidate;
          break;
        }
      }
    } else if (dimensions->size() == 1) {
      chosen_dimension = &dimensions->items()[0];
    }
    if (chosen_dimension == nullptr) {
      out.error_code = 22;
      out.exit_code = 3;
      out.message = "dimension is required for " + std::string(action_name);
      return out;
    }
  }
  out.dimension = target::string_field(*chosen_dimension, "name");
  const model::JsonValue* target_required = target::member(*chosen_dimension, "target_required");
  const bool requires_target = target_required != nullptr && target_required->is_boolean() &&
                               target_required->as_boolean();
  if (requires_target && target_value.empty()) {
    out.error_code = 23;
    out.exit_code = 3;
    out.message = "target is required for dimension " + out.dimension;
    return out;
  }
  if (target_value.size() > 1024) {
    out.error_code = 23;
    out.exit_code = 3;
    out.message = "target exceeds 1024 characters";
    return out;
  }
  model::JsonValue properties = model::JsonValue::object();
  model::JsonValue required = model::JsonValue::array();
  const model::JsonValue* levels[2] = {target::member(*action, "input_schema"),
                                       target::member(*chosen_dimension, "input_schema")};
  for (const model::JsonValue* level : levels) {
    if (level == nullptr || !level->is_object()) continue;
    if (const model::JsonValue* props = level->find("properties");
        props != nullptr && props->is_object()) {
      for (const auto& entry : props->members()) {
        const model::JsonValue* existing = properties.find(entry.first);
        if (existing != nullptr && existing->dump_compact() != entry.second.dump_compact()) {
          out.error_code = 23;
          out.exit_code = 3;
          out.message = "conflicting property schema: " + entry.first;
          return out;
        }
        properties.set(entry.first, entry.second);
      }
    }
    if (const model::JsonValue* req = level->find("required"); req != nullptr && req->is_array()) {
      for (const model::JsonValue& key : req->items()) {
        if (key.is_string()) required.push(key);
      }
    }
  }
  model::JsonValue schema = model::JsonValue::object();
  schema.set("type", model::JsonValue::string("object"));
  schema.set("properties", std::move(properties));
  schema.set("required", std::move(required));
  schema.set("additionalProperties", model::JsonValue::boolean(false));
  std::string error;
  if (!matches_schema(schema, args, error)) {
    out.error_code = 23;
    out.exit_code = 3;
    out.message = error;
    return out;
  }
  const std::string confirmation_default = target::string_field(catalog, "confirmation_default");
  bool sensitive = false;
  if (const model::JsonValue* list = target::member(catalog, "sensitive_dimensions");
      list != nullptr && list->is_array()) {
    for (const model::JsonValue& item : list->items()) {
      if (item.is_string() && item.as_string() == out.dimension) {
        sensitive = true;
        break;
      }
    }
  }
  const model::JsonValue* read_only = target::member(*action, "read_only");
  const bool writable = read_only != nullptr && read_only->is_boolean() && !read_only->as_boolean();
  const model::JsonValue* action_confirmation = target::member(*action, "confirmation");
  const model::JsonValue* dimension_confirmation = target::member(*chosen_dimension, "confirmation");
  out.needs_confirmation = writable || sensitive || confirmation_default == "required" ||
      (action_confirmation != nullptr && action_confirmation->is_string() &&
       action_confirmation->as_string() == "required") ||
      (dimension_confirmation != nullptr && dimension_confirmation->is_string() &&
       dimension_confirmation->as_string() == "required");
  if (out.needs_confirmation && !confirm) {
    out.error_code = 13;
    out.exit_code = static_cast<int>(ExitState::kConfirmationRequired);
    out.message = "confirmation required for " + std::string(action_name);
    out.suggestion = "review the target and arguments, then append --confirm";
    return out;
  }
  model::JsonValue step = model::JsonValue::object();
  step.set("action", model::JsonValue::string(std::string(action_name)));
  step.set("dimension", model::JsonValue::string(out.dimension));
  if (!target_value.empty()) step.set("target", model::JsonValue::string(std::string(target_value)));
  step.set("args", args);
  step.set("confirm", model::JsonValue::boolean(confirm));
  out.step = std::move(step);
  return out;
}

inline model::JsonValue build_program_json(const model::JsonValue& catalog,
                                           const model::JsonValue& step) {
  model::JsonValue program = model::JsonValue::object();
  program.set("v", model::JsonValue::integer(std::int64_t{1}));
  program.set("backend", model::JsonValue::string(target::string_field(catalog, "backend")));
  model::JsonValue steps = model::JsonValue::array();
  steps.push(step);
  program.set("steps", std::move(steps));
  return program;
}

}  // namespace universal
}  // namespace app
}  // namespace cli
}  // namespace gda
