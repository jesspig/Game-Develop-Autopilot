#pragma once

#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/observability/sanitize_policy.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot::composition::actions {

using Json = util::JsonValue;

struct DimensionSpec {
  std::string name;
  std::string description;
  bool target_required = false;
  std::string confirmation;
  Json input_schema{Json::object_tag};
};

struct ActionSpec {
  std::string name;
  std::string description;
  bool read_only = false;
  std::string confirmation;
  std::string default_dimension;
  std::vector<DimensionSpec> dimensions;
  Json input_schema{Json::object_tag};
  Json result_schema;
};

struct Catalog {
  int protocol_version = 1;
  std::string instance_id;
  std::string backend;
  std::string backend_version;
  std::string confirmation_default = "required";
  std::vector<std::string> sensitive_dimensions;
  std::vector<ActionSpec> actions;
};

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

inline bool valid_confirmation(std::string_view text) {
  return text == "required" || text == "optional";
}

inline bool check_allowed_fields(const Json &object, const std::set<std::string_view> &allowed,
                                 std::string &error) {
  if (!object.IsObject()) {
    error = "expected an object";
    return false;
  }
  for (const auto &entry : object.GetObject()) {
    if (allowed.count(entry.first) == 0) {
      error = "unexpected field: " + entry.first;
      return false;
    }
  }
  return true;
}

inline bool required_string(const Json &object, std::string_view key, std::size_t max_length,
                           std::string &out, std::string &error) {
  const Json *value = object.Find(key);
  if (value == nullptr || !value->IsString()) {
    error = "missing string field: " + std::string(key);
    return false;
  }
  out = value->GetString();
  if (out.empty() || out.size() > max_length) {
    error = "invalid string length for field: " + std::string(key);
    return false;
  }
  return true;
}

inline bool valid_schema_type(std::string_view text) {
  return text == "string" || text == "integer" || text == "number" ||
         text == "boolean" || text == "object" || text == "array" || text == "null";
}

inline bool matches_schema_type(const Json &value, std::string_view type) {
  if (type == "string") return value.IsString();
  if (type == "integer") return value.IsInt();
  if (type == "number") return value.IsNumber();
  if (type == "boolean") return value.IsBool();
  if (type == "object") return value.IsObject();
  if (type == "array") return value.IsArray();
  if (type == "null") return value.IsNull();
  return true;
}

inline std::size_t utf8_code_points(const std::string &text) {
  std::size_t count = 0;
  for (const unsigned char ch : text) {
    if ((ch & 0xC0U) != 0x80U) ++count;
  }
  return count;
}

inline bool valid_pattern_syntax(const std::string &pattern) {
  if (pattern.size() > 256) return false;
  if (pattern.find("(?=") != std::string::npos || pattern.find("(?!") != std::string::npos ||
      pattern.find("(?<=") != std::string::npos || pattern.find("(?<!") != std::string::npos) {
    return false;
  }
  for (std::size_t i = 1; i < pattern.size(); ++i) {
    if (pattern[i - 1] == '\\' && pattern[i] >= '1' && pattern[i] <= '9') return false;
  }
  int group_depth = 0;
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    if (pattern[i] == '\\') {
      ++i;
      continue;
    }
    if (pattern[i] == '(') ++group_depth;
    if (pattern[i] == ')') {
      --group_depth;
      if (group_depth < 0) return false;
    }
  }
  if (group_depth != 0) return false;
  try {
    std::regex compiled(pattern, std::regex::ECMAScript);
    return true;
  } catch (...) {
    return false;
  }
}

inline bool validate_schema(const Json &schema, std::string &error, int depth = 1) {
  static const std::set<std::string_view> allowed = {
      "type", "required", "properties", "items", "enum", "minimum",
      "maximum", "minLength", "maxLength", "pattern", "additionalProperties"};
  if (depth > 16) {
    error = "schema nesting exceeds limit";
    return false;
  }
  if (!check_allowed_fields(schema, allowed, error)) return false;
  std::string type;
  if (const Json *node = schema.Find("type")) {
    if (!node->IsString() || !valid_schema_type(node->GetString())) {
      error = "invalid schema type";
      return false;
    }
    type = node->GetString();
  }
  if (const Json *properties = schema.Find("properties")) {
    if (!properties->IsObject()) {
      error = "properties must be an object";
      return false;
    }
    for (const auto &entry : properties->GetObject()) {
      if (entry.first.empty() || entry.first.size() > 64 ||
          !validate_schema(entry.second, error, depth + 1)) {
        error = "invalid property schema: " + entry.first;
        return false;
      }
    }
  }
  if (const Json *required = schema.Find("required")) {
    if (!required->IsArray()) {
      error = "required must be an array";
      return false;
    }
    const Json *properties = schema.Find("properties");
    std::set<std::string> seen;
    for (const Json &item : required->GetArray()) {
      if (!item.IsString() || !seen.insert(item.GetString()).second) {
        error = "required contains a duplicate or non-string entry";
        return false;
      }
      if (properties == nullptr || properties->Find(item.GetString()) == nullptr) {
        error = "required key is not declared in properties";
        return false;
      }
    }
  }
  if (const Json *items = schema.Find("items")) {
    if (!validate_schema(*items, error, depth + 1)) return false;
  }
  if (const Json *enum_values = schema.Find("enum")) {
    if (!enum_values->IsArray() || enum_values->GetArray().empty()) {
      error = "enum must be a non-empty array";
      return false;
    }
    std::set<std::string> seen;
    for (const Json &item : enum_values->GetArray()) {
      if (!type.empty() && !matches_schema_type(item, type)) {
        error = "enum element does not match declared type";
        return false;
      }
      if (!seen.insert(item.Dump()).second) {
        error = "enum contains duplicate values";
        return false;
      }
    }
  }
  const bool numeric = type.empty() || type == "integer" || type == "number";
  double lower = 0;
  double upper = 0;
  bool has_lower = false;
  bool has_upper = false;
  if (const Json *minimum = schema.Find("minimum")) {
    if (!numeric || !minimum->IsNumber()) {
      error = "minimum requires numeric type";
      return false;
    }
    lower = minimum->IsInt() ? static_cast<double>(minimum->GetInt()) : minimum->GetDouble();
    has_lower = true;
  }
  if (const Json *maximum = schema.Find("maximum")) {
    if (!numeric || !maximum->IsNumber()) {
      error = "maximum requires numeric type";
      return false;
    }
    upper = maximum->IsInt() ? static_cast<double>(maximum->GetInt()) : maximum->GetDouble();
    has_upper = true;
  }
  if (has_lower && has_upper && lower > upper) {
    error = "minimum exceeds maximum";
    return false;
  }
  const bool textual = type.empty() || type == "string";
  std::size_t min_length = 0;
  std::size_t max_length = 0;
  bool has_min_length = false;
  bool has_max_length = false;
  if (const Json *node = schema.Find("minLength")) {
    if (!textual || !node->IsInt() || node->GetInt() < 0) {
      error = "minLength requires non-negative integer";
      return false;
    }
    min_length = static_cast<std::size_t>(node->GetInt());
    has_min_length = true;
  }
  if (const Json *node = schema.Find("maxLength")) {
    if (!textual || !node->IsInt() || node->GetInt() < 0) {
      error = "maxLength requires non-negative integer";
      return false;
    }
    max_length = static_cast<std::size_t>(node->GetInt());
    has_max_length = true;
  }
  if (has_min_length && has_max_length && min_length > max_length) {
    error = "minLength exceeds maxLength";
    return false;
  }
  if (const Json *node = schema.Find("pattern")) {
    if (!textual || !node->IsString() || !valid_pattern_syntax(node->GetString())) {
      error = "invalid pattern";
      return false;
    }
  }
  if (const Json *node = schema.Find("additionalProperties")) {
    if (!node->IsBool()) {
      error = "additionalProperties must be boolean";
      return false;
    }
  }
  return true;
}

inline bool validate_args(const Json &schema, const Json &value, std::string &error,
                          const std::string &path = "$", int depth = 1) {
  if (depth > 16) {
    error = path + ": nesting exceeds limit";
    return false;
  }
  if (const Json *type = schema.Find("type")) {
    if (!matches_schema_type(value, type->GetString())) {
      error = path + ": type mismatch";
      return false;
    }
  }
  if (const Json *enum_values = schema.Find("enum")) {
    bool found = false;
    for (const Json &item : enum_values->GetArray()) {
      if (item == value) {
        found = true;
        break;
      }
    }
    if (!found) {
      error = path + ": value not in enum";
      return false;
    }
  }
  if (value.IsNumber()) {
    const double number = value.IsInt() ? static_cast<double>(value.GetInt()) : value.GetDouble();
    if (const Json *minimum = schema.Find("minimum")) {
      const double lower =
          minimum->IsInt() ? static_cast<double>(minimum->GetInt()) : minimum->GetDouble();
      if (number < lower) {
        error = path + ": below minimum";
        return false;
      }
    }
    if (const Json *maximum = schema.Find("maximum")) {
      const double upper =
          maximum->IsInt() ? static_cast<double>(maximum->GetInt()) : maximum->GetDouble();
      if (number > upper) {
        error = path + ": above maximum";
        return false;
      }
    }
  }
  if (value.IsString()) {
    const std::string text = value.GetString();
    const std::size_t length = utf8_code_points(text);
    if (const Json *node = schema.Find("minLength")) {
      if (length < static_cast<std::size_t>(node->GetInt())) {
        error = path + ": shorter than minLength";
        return false;
      }
    }
    if (const Json *node = schema.Find("maxLength")) {
      if (length > static_cast<std::size_t>(node->GetInt())) {
        error = path + ": longer than maxLength";
        return false;
      }
    }
    if (const Json *node = schema.Find("pattern")) {
      if (!std::regex_search(text, std::regex(node->GetString(), std::regex::ECMAScript))) {
        error = path + ": pattern mismatch";
        return false;
      }
    }
  }
  if (value.IsObject()) {
    const Json *properties = schema.Find("properties");
    const Json *additional = schema.Find("additionalProperties");
    const bool allow_extra = additional != nullptr && additional->GetBool();
    for (const auto &entry : value.GetObject()) {
      if (properties == nullptr || properties->Find(entry.first) == nullptr) {
        if (!allow_extra) {
          error = path + "." + entry.first + ": unexpected field";
          return false;
        }
        continue;
      }
      if (!validate_args(properties->At(entry.first), entry.second, error,
                         path + "." + entry.first, depth + 1)) {
        return false;
      }
    }
    if (const Json *required = schema.Find("required")) {
      for (const Json &key : required->GetArray()) {
        if (value.Find(key.GetString()) == nullptr) {
          error = path + "." + key.GetString() + ": missing required field";
          return false;
        }
      }
    }
  }
  if (value.IsArray()) {
    if (const Json *items = schema.Find("items")) {
      std::size_t index = 0;
      for (const Json &item : value.GetArray()) {
        if (!validate_args(*items, item, error, path + "[" + std::to_string(index) + "]", depth + 1)) {
          return false;
        }
        ++index;
      }
    }
  }
  return true;
}

inline bool parse_dimension(const Json &node, DimensionSpec &out, std::string &error) {
  static const std::set<std::string_view> allowed = {
      "name", "description", "target_required", "confirmation", "input_schema"};
  if (!check_allowed_fields(node, allowed, error)) return false;
  if (!required_string(node, "name", 64, out.name, error) || !valid_identifier(out.name)) {
    error = "invalid dimension name";
    return false;
  }
  if (!required_string(node, "description", 512, out.description, error)) return false;
  const Json *target = node.Find("target_required");
  if (target == nullptr || !target->IsBool()) {
    error = "missing boolean target_required for dimension " + out.name;
    return false;
  }
  out.target_required = target->GetBool();
  if (const Json *confirmation = node.Find("confirmation")) {
    if (!confirmation->IsString() || !valid_confirmation(confirmation->GetString())) {
      error = "invalid dimension confirmation";
      return false;
    }
    out.confirmation = confirmation->GetString();
  }
  const Json *schema = node.Find("input_schema");
  if (schema == nullptr || !schema->IsObject()) {
    error = "missing object input_schema for dimension " + out.name;
    return false;
  }
  if (!validate_schema(*schema, error)) return false;
  out.input_schema = *schema;
  return true;
}

inline bool parse_action(const Json &node, ActionSpec &out, std::string &error) {
  static const std::set<std::string_view> allowed = {
      "name", "description", "read_only", "confirmation", "dimensions",
      "default_dimension", "input_schema", "result_schema"};
  if (!check_allowed_fields(node, allowed, error)) return false;
  if (!required_string(node, "name", 64, out.name, error) || !valid_identifier(out.name)) {
    error = "invalid action name";
    return false;
  }
  if (!required_string(node, "description", 512, out.description, error)) return false;
  const Json *read_only = node.Find("read_only");
  if (read_only == nullptr || !read_only->IsBool()) {
    error = "missing boolean read_only for action " + out.name;
    return false;
  }
  out.read_only = read_only->GetBool();
  if (const Json *confirmation = node.Find("confirmation")) {
    if (!confirmation->IsString() || !valid_confirmation(confirmation->GetString())) {
      error = "invalid action confirmation";
      return false;
    }
    out.confirmation = confirmation->GetString();
  }
  const Json *schema = node.Find("input_schema");
  if (schema == nullptr || !schema->IsObject()) {
    error = "missing object input_schema for action " + out.name;
    return false;
  }
  if (!validate_schema(*schema, error)) return false;
  out.input_schema = *schema;
  if (const Json *result = node.Find("result_schema")) {
    if (!result->IsObject()) {
      error = "result_schema must be an object";
      return false;
    }
    if (!validate_schema(*result, error)) return false;
    out.result_schema = *result;
  }
  const Json *dimensions = node.Find("dimensions");
  if (dimensions == nullptr || !dimensions->IsArray() || dimensions->GetArray().empty()) {
    error = "missing non-empty dimensions for action " + out.name;
    return false;
  }
  std::set<std::string> names;
  for (const Json &item : dimensions->GetArray()) {
    DimensionSpec dimension;
    if (!parse_dimension(item, dimension, error)) return false;
    if (!names.insert(dimension.name).second) {
      error = "duplicate dimension name in action " + out.name;
      return false;
    }
    out.dimensions.push_back(std::move(dimension));
  }
  if (const Json *default_dimension = node.Find("default_dimension")) {
    if (!default_dimension->IsString() ||
        names.count(default_dimension->GetString()) == 0) {
      error = "default_dimension must name a declared dimension";
      return false;
    }
    out.default_dimension = default_dimension->GetString();
  }
  return true;
}

inline bool parse_catalog(const Json &root, Catalog &out, std::string &error) {
  static const std::set<std::string_view> allowed = {
      "surface", "protocol_version", "instance_id", "backend", "backend_version",
      "confirmation_default", "sensitive_dimensions", "actions", "extensions"};
  if (!check_allowed_fields(root, allowed, error)) return false;
  std::string surface;
  if (!required_string(root, "surface", 32, surface, error) || surface != "actions") {
    error = "catalog surface must be actions";
    return false;
  }
  const Json *version = root.Find("protocol_version");
  if (version == nullptr || !version->IsInt() || version->GetInt() != 1) {
    error = "catalog protocol_version must be 1";
    return false;
  }
  out.protocol_version = 1;
  if (!required_string(root, "instance_id", 128, out.instance_id, error)) return false;
  if (!required_string(root, "backend", 64, out.backend, error)) return false;
  if (const Json *backend_version = root.Find("backend_version")) {
    if (!backend_version->IsString() || backend_version->GetString().size() > 64) {
      error = "invalid backend_version";
      return false;
    }
    out.backend_version = backend_version->GetString();
  }
  std::string confirmation_default;
  if (!required_string(root, "confirmation_default", 32, confirmation_default, error) ||
      !valid_confirmation(confirmation_default)) {
    error = "invalid confirmation_default";
    return false;
  }
  out.confirmation_default = confirmation_default;
  const Json *sensitive = root.Find("sensitive_dimensions");
  if (sensitive == nullptr || !sensitive->IsArray()) {
    error = "missing sensitive_dimensions array";
    return false;
  }
  for (const Json &item : sensitive->GetArray()) {
    if (!item.IsString() || !valid_identifier(item.GetString())) {
      error = "invalid sensitive dimension name";
      return false;
    }
    out.sensitive_dimensions.push_back(item.GetString());
  }
  const Json *actions = root.Find("actions");
  if (actions == nullptr || !actions->IsArray() || actions->GetArray().empty()) {
    error = "missing non-empty actions array";
    return false;
  }
  std::set<std::string> names;
  for (const Json &item : actions->GetArray()) {
    ActionSpec action;
    if (!parse_action(item, action, error)) return false;
    if (!names.insert(action.name).second) {
      error = "duplicate action name: " + action.name;
      return false;
    }
    out.actions.push_back(std::move(action));
  }
  ::game_develop_autopilot::sanitize_policy::set_sensitive_dimensions(
      out.sensitive_dimensions);
  return true;
}

struct Binding {
  const ActionSpec *action = nullptr;
  const DimensionSpec *dimension = nullptr;
};

inline int resolve_binding(const Catalog &catalog, const std::string &backend,
                           const std::string &action_name,
                           const std::string &dimension_name, Binding &out,
                           std::string &error) {
  if (backend != catalog.backend) {
    error = "catalog backend mismatch";
    return 24;
  }
  const ActionSpec *action = nullptr;
  for (const ActionSpec &candidate : catalog.actions) {
    if (candidate.name == action_name) {
      action = &candidate;
      break;
    }
  }
  if (action == nullptr) {
    error = "unknown action: " + action_name;
    return 21;
  }
  std::string effective = dimension_name;
  if (effective.empty()) {
    if (action->default_dimension.empty() && action->dimensions.size() != 1) {
      error = "dimension required for action: " + action_name;
      return 22;
    }
    effective = action->default_dimension.empty() ? action->dimensions.front().name
                                                  : action->default_dimension;
  }
  const DimensionSpec *dimension = nullptr;
  for (const DimensionSpec &candidate : action->dimensions) {
    if (candidate.name == effective) {
      dimension = &candidate;
      break;
    }
  }
  if (dimension == nullptr) {
    error = "unknown dimension: " + effective;
    return 22;
  }
  out.action = action;
  out.dimension = dimension;
  return 0;
}

inline bool merged_schema(const Json &action_schema, const Json &dimension_schema,
                          Json &out, std::string &error) {
  static const std::set<std::string_view> level_allowed = {
      "type", "properties", "required", "additionalProperties"};
  for (const Json *level : {&action_schema, &dimension_schema}) {
    if (!check_allowed_fields(*level, level_allowed, error)) return false;
    if (const Json *type = level->Find("type")) {
      if (!type->IsString() || type->GetString() != "object") {
        error = "action and dimension schemas must be objects";
        return false;
      }
    }
    if (const Json *extra = level->Find("additionalProperties")) {
      if (!extra->IsBool() || extra->GetBool()) {
        error = "additionalProperties must be false";
        return false;
      }
    }
  }
  Json properties(Json::object_tag);
  std::set<std::string> required;
  for (const Json *level : {&action_schema, &dimension_schema}) {
    if (const Json *props = level->Find("properties")) {
      if (!props->IsObject()) {
        error = "properties must be an object";
        return false;
      }
      for (const auto &entry : props->GetObject()) {
        if (const Json *existing = properties.Find(entry.first)) {
          if (*existing != entry.second) {
            error = "conflicting property schema: " + entry.first;
            return false;
          }
        } else {
          properties[entry.first] = entry.second;
        }
      }
    }
    if (const Json *req = level->Find("required")) {
      if (!req->IsArray()) {
        error = "required must be an array";
        return false;
      }
      for (const Json &key : req->GetArray()) {
        if (!key.IsString() || properties.Find(key.GetString()) == nullptr) {
          error = "required key not declared in merged properties";
          return false;
        }
        required.insert(key.GetString());
      }
    }
  }
  Json required_array(Json::array_tag);
  for (const std::string &key : required) required_array.PushBack(Json(key));
  out = Json::Object{{"type", "object"},
                     {"properties", std::move(properties)},
                     {"required", std::move(required_array)},
                     {"additionalProperties", false}};
  return true;
}

inline int validate_step(const Catalog &catalog, const std::string &backend,
                         const Json &step, Binding &binding, std::string &error) {
  const Json *action_node = step.Find("action");
  if (action_node == nullptr || !action_node->IsString() ||
      !valid_identifier(action_node->GetString())) {
    error = "invalid action field";
    return 21;
  }
  std::string dimension_name;
  if (const Json *dimension_node = step.Find("dimension")) {
    if (!dimension_node->IsString() || !valid_identifier(dimension_node->GetString())) {
      error = "invalid dimension field";
      return 22;
    }
    dimension_name = dimension_node->GetString();
  }
  const int binding_code = resolve_binding(catalog, backend, action_node->GetString(),
                                           dimension_name, binding, error);
  if (binding_code != 0) return binding_code;
  const Json *target = step.Find("target");
  if (binding.dimension->target_required) {
    if (target == nullptr || !target->IsString() || target->GetString().empty()) {
      error = "target is required for dimension " + binding.dimension->name;
      return 23;
    }
  }
  if (target != nullptr && (!target->IsString() || target->GetString().size() > 1024)) {
    error = "target must be a string of at most 1024 characters";
    return 23;
  }
  Json schema;
  if (!merged_schema(binding.action->input_schema, binding.dimension->input_schema, schema,
                     error)) {
    return 23;
  }
  Json args(Json::object_tag);
  if (const Json *provided = step.Find("args")) {
    if (!provided->IsObject()) {
      error = "args must be an object";
      return 23;
    }
    args = *provided;
  }
  if (!validate_args(schema, args, error)) return 23;
  return 0;
}

inline bool is_sensitive_dimension(const Catalog &catalog, const std::string &dimension) {
  for (const std::string &entry : catalog.sensitive_dimensions) {
    if (entry == dimension) return true;
  }
  return false;
}

inline bool needs_confirmation(const Catalog &catalog, const Binding &binding) {
  if (binding.action == nullptr || binding.dimension == nullptr) return true;
  if (!binding.action->read_only) return true;
  if (is_sensitive_dimension(catalog, binding.dimension->name)) return true;
  if (binding.action->confirmation == "required" ||
      binding.dimension->confirmation == "required" ||
      catalog.confirmation_default == "required") {
    return true;
  }
  return false;
}

inline bool step_confirm_granted(const Json &step) {
  const Json *confirm = step.Find("confirm");
  return confirm != nullptr && confirm->IsBool() && confirm->GetBool();
}

inline int cli_gate_code(const Catalog &catalog, const std::string &backend,
                         const Json &step, Binding &binding, std::string &error,
                         bool export_in_progress = false) {
  const int code = validate_step(catalog, backend, step, binding, error);
  if (code != 0) return code;
  if (export_in_progress && !binding.action->read_only) {
    error = "export in progress";
    return 11;
  }
  if (needs_confirmation(catalog, binding) && !step_confirm_granted(step)) {
    error = "confirmation required";
    return 4;
  }
  return 0;
}

inline int backend_gate_code(const Catalog &catalog, const std::string &backend,
                             const Json &step, Binding &binding, std::string &error,
                             bool export_in_progress = false) {
  const int code = validate_step(catalog, backend, step, binding, error);
  if (code != 0) return code;
  if (export_in_progress && !binding.action->read_only) {
    error = "export in progress";
    return 11;
  }
  if (needs_confirmation(catalog, binding) && !step_confirm_granted(step)) {
    error = "confirmation required";
    return 13;
  }
  return 0;
}
}
