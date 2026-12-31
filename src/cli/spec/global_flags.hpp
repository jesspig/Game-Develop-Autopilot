#pragma once

#include <string_view>

#include "spec/flag_types.hpp"

namespace gda {
namespace cli {
namespace spec {

struct GlobalFlag {
  std::string_view name;
  FlagType type;
  std::string_view key;
  std::string_view description;
};

inline constexpr GlobalFlag global_flags[] = {
    {"--id", FlagType::kString, "id", "Select an editor instance by ID."},
    {"--project", FlagType::kString, "project", "Select the editor for this project directory."},
    {"--socket", FlagType::kString, "socketText", "Select an explicit IPC endpoint."},
    {"--timeout", FlagType::kString, "timeoutText", "Request timeout in seconds."},
    {"--auth-timeout", FlagType::kString, "authTimeoutText", "Authentication timeout in seconds."},
    {"--wait", FlagType::kString, "waitText", "Wait for completion in seconds. Defaults to the request timeout. Use 0 to return the task ID immediately."},
    {"--format", FlagType::kString, "formatText", "Output format: json."},
    {"--fields", FlagType::kString, "fieldsText", "Project result objects to the listed comma-separated keys."},
    {"--dry-run", FlagType::kBoolean, "dryRun", "Validate syntax, targets and confirmation gates against the discovered catalog without running or writing."},
    {"--pretty", FlagType::kBoolean, "pretty", "Indent JSON output."},
    {"--json", FlagType::kBoolean, "json", "Use JSON output."},
    {"--help", FlagType::kBoolean, "help", "Show command usage."},
    {"--version", FlagType::kBoolean, "version", "Show the CLI version."},
};

bool global_flag_type(std::string_view name, FlagType& type);
std::string_view flag_option_key(std::string_view name);

}  // namespace spec
}  // namespace cli
}  // namespace gda