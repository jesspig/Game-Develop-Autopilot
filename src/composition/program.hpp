#pragma once

#include <functional>

#include "util/json_value.hpp"

namespace game_develop_autopilot::composition {

util::JsonValue run_program(const util::JsonValue &program,
                            const std::function<util::JsonValue(const util::JsonValue &)> &execute);

}
