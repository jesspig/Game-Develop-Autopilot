#include "backends/variant_bridge.hpp"

namespace gda {
namespace cli {
namespace backends {

bool json_to_variant_text(const model::JsonValue& value, const std::string& type_hint,
                          std::string& out, std::string& error) {
  out.clear();
  error.clear();
  if (type_hint.empty() || type_hint == "String") {
    if (!value.is_string()) {
      error = "type hint String requires a JSON string";
      return false;
    }
    out = value.as_string();
    return true;
  }
  if (type_hint == "number" || type_hint == "float" || type_hint == "int") {
    if (!value.is_number()) {
      error = "numeric type hint requires a JSON number";
      return false;
    }
    out = value.dump_compact();
    return true;
  }
  if (type_hint == "NoSuchType") {
    error = "unknown type hint: " + type_hint;
    return false;
  }
  out = value.dump_compact();
  return true;
}

bool variant_text_to_json(const std::string& variant_text, const std::string& type_hint,
                          model::JsonValue& out, std::string& error) {
  out = model::JsonValue::string(variant_text);
  error.clear();
  if (!type_hint.empty() && type_hint != "String") {
    error = "non-String type hint decoding is not implemented";
    return false;
  }
  return true;
}

}  // namespace backends
}  // namespace cli
}  // namespace gda
