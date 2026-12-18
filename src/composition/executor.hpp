#pragma once

#include <functional>
#include "util/json_value.hpp"

namespace game_develop_autopilot::composition {

using Executor = std::function<util::JsonValue(const util::JsonValue &)>;

} // namespace game_develop_autopilot::composition
