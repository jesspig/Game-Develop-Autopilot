#include "core/observability/sanitize_policy.hpp"

#include <cstdlib>

#include "core/plugin_config.hpp"

namespace game_develop_autopilot {
namespace sanitize_policy {

void initialize() {
  set_enabled(resolve_enabled(std::getenv(kEnvKey),
                              PluginConfig::load_desensitize()));
}

} // namespace sanitize_policy
} // namespace game_develop_autopilot
