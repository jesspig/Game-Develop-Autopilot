#pragma once

#include <set>
#include <string>
#include <string_view>
#include <vector>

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
  out.input_schema = *schema;
  if (const Json *result = node.Find("result_schema")) {
    if (!result->IsObject()) {
      error = "result_schema must be an object";
      return false;
    }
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
  return true;
}

}
