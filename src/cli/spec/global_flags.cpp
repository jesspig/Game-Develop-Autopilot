#include "spec/global_flags.hpp"

namespace gda::cli::spec {

bool global_flag_type(std::string_view name, FlagType& type) {
  if (name == "--backend") { type = FlagType::kString; return true; }
  for (const auto& flag : global_flags) {
    if (flag.name != name) continue;
    type = flag.type;
    return true;
  }
  return false;
}

std::string_view flag_option_key(std::string_view name) {
  if (name == "--backend") return "backend";
  for (const auto& flag : global_flags) if (flag.name == name) return flag.key;
  return {};
}

}
