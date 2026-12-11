#pragma once

#include <string>
#include <vector>

#include "app/commands/context.hpp"

namespace gda {
namespace cli {
namespace app {

int driver_command(const CommandContext& context, const std::string& subcommand,
                    const std::vector<std::string>& positional);

std::string default_backend(const std::string& cli_home);
bool write_default_backend(const std::string& cli_home, const std::string& backend,
                            std::string& error);

}  // namespace app
}  // namespace cli
}  // namespace gda
