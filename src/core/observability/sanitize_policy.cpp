#include "core/observability/sanitize_policy.hpp"

#include <cstdlib>

#include "core/plugin_config.hpp"

namespace game_develop_autopilot {
namespace sanitize_policy {

void initialize() {
  const bool config_value =
      detail::env_declared(std::getenv(kEnvKey)).has_value()
          ? true
          : PluginConfig::load_desensitize();
  set_enabled(resolve_enabled(std::getenv(kEnvKey), config_value));
}

} // namespace sanitize_policy
} // namespace game_develop_autopilot
