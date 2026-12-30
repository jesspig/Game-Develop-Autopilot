#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "app/commands/context.hpp"

namespace gda {
namespace cli {
namespace app {

int test_command(const CommandContext& context, const std::vector<std::string>& args);
bool export_preset_path_token(std::string_view name, std::string& out);

}
}
}
