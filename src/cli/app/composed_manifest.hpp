#pragma once

#include <string>
#include <vector>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace app {

model::JsonValue composed_manifest();
bool composed_manifest_filter(const std::string& verb, const std::string& dimension, model::JsonValue& out,
                              std::string& error);
bool composed_help(const std::vector<std::string>& args, model::JsonValue& out, std::string& error);

}  // namespace app
}  // namespace cli
}  // namespace gda
