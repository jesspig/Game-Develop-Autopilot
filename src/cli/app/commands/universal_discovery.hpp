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
                      "run gda driver list to see available backends", "backend", 1};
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
                      "run gda driver status or register an instance", "instance", 1};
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

}  // namespace universal
}  // namespace app
}  // namespace cli
}  // namespace gda
