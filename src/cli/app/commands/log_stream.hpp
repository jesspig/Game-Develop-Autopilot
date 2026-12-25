#pragma once

#include <string>
#include <vector>

#include "app/commands/context.hpp"

namespace gda {
namespace cli {
namespace app {

int log_stream_command(const CommandContext& context, const std::vector<std::string>& args);

}  // namespace app
}  // namespace cli
}  // namespace gda
