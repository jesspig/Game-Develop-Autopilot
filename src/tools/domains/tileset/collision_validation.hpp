#ifndef GDA_COLLISION_VALIDATION_HPP
#define GDA_COLLISION_VALIDATION_HPP

namespace game_develop_autopilot {
namespace tileset_detail {

inline bool physics_layer_valid(int layer, int layer_count) {
  return layer >= 0 && layer < layer_count;
}

} // namespace tileset_detail
} // namespace game_develop_autopilot

#endif
