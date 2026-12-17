#pragma once

#include <string_view>

#include "spec/flag_types.hpp"

namespace gda {
namespace cli {
namespace spec {

bool global_flag_type(std::string_view name, FlagType& type);
std::string_view flag_option_key(std::string_view name);

}  // namespace spec
}  // namespace cli
}  // namespace gda
