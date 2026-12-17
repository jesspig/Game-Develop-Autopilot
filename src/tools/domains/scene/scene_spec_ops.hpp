#ifndef GDA_SCENE_SPEC_OPS_HPP
#define GDA_SCENE_SPEC_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace scene_spec_ops {

inline constexpr int SPEC_MAX_DEPTH = 32;
inline constexpr int SPEC_MAX_NODES = 500;

game_develop_autopilot::util::JsonValue handle_build_from_spec(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_spawn_bundle(const game_develop_autopilot::util::JsonValue &args);

} // namespace scene_spec_ops
} // namespace game_develop_autopilot

#endif
