#pragma once

#include <string>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace backends {

bool json_to_variant_text(const model::JsonValue& value, const std::string& type_hint,
                          std::string& out, std::string& error);
bool variant_text_to_json(const std::string& variant_text, const std::string& type_hint,
                          model::JsonValue& out, std::string& error);

}  // namespace backends
}  // namespace cli
}  // namespace gda
