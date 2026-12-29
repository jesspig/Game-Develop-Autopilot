#include "backends/variant_bridge.hpp"

#include <algorithm>
#include <string>

#include "model/json_parse.hpp"

namespace gda {
namespace cli {
namespace backends {

bool is_variant_type(const std::string& type_hint) {
  for (std::size_t i = 0; i < kVariantTypeCount; ++i) {
    if (type_hint == kVariantTypeNames[i]) return true;
  }
  return false;
}

bool json_to_variant_text(const model::JsonValue& value, const std::string& type_hint,
                          std::string& out, std::string& error) {
  out.clear();
  error.clear();
  if (!is_variant_type(type_hint)) {
    error = "unknown variant type: " + type_hint;
    return false;
  }
  const bool scalar_string = type_hint == "String" || type_hint == "StringName" || type_hint == "NodePath";
  if (scalar_string && !value.is_string()) {
    error = type_hint + " requires a JSON string";
    return false;
  }
  const bool scalar_number = type_hint == "int" || type_hint == "float";
  if (scalar_number && !value.is_number()) {
    error = type_hint + " requires a JSON number";
    return false;
  }
  if (type_hint == "bool" && !value.is_boolean()) {
    error = "bool requires a JSON boolean";
    return false;
  }
  const bool aggregate = value.is_array() || value.is_object();
  if (!scalar_string && !scalar_number && type_hint != "bool" && !aggregate) {
    error = type_hint + " requires a JSON object or array";
    return false;
  }
  out = scalar_string ? value.as_string() : value.dump_compact();
  return true;
}

bool variant_text_to_json(const std::string& variant_text, const std::string& type_hint,
                          model::JsonValue& out, std::string& error) {
  out = model::JsonValue();
  error.clear();
  if (!is_variant_type(type_hint)) {
    error = "unknown variant type: " + type_hint;
    return false;
  }
  if (!model::parse_json(variant_text, out, error)) return false;
  const bool scalar_string = type_hint == "String" || type_hint == "StringName" || type_hint == "NodePath";
  if (scalar_string && !out.is_string()) {
    error = type_hint + " requires a JSON string payload";
    out = model::JsonValue();
    return false;
  }
  const bool scalar_number = type_hint == "int" || type_hint == "float";
  if (scalar_number && !out.is_number()) {
    error = type_hint + " requires a JSON number payload";
    out = model::JsonValue();
    return false;
  }
  if (type_hint == "bool" && !out.is_boolean()) {
    error = "bool requires a JSON boolean payload";
    out = model::JsonValue();
    return false;
  }
  const bool aggregate = out.is_array() || out.is_object();
  if (!scalar_string && !scalar_number && type_hint != "bool" && !aggregate) {
    error = type_hint + " requires a JSON object or array payload";
    out = model::JsonValue();
    return false;
  }
  return true;
}

}  // namespace backends
}  // namespace cli
}  // namespace gda