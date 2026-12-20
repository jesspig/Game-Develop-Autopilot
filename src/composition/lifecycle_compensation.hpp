#ifndef GDA_COMPOSITION_LIFECYCLE_COMPENSATION_HPP
#define GDA_COMPOSITION_LIFECYCLE_COMPENSATION_HPP

#include <cstdint>

namespace game_develop_autopilot {
namespace composition {
namespace lifecycle_compensation {

inline bool action_committed(uint64_t version_before, uint64_t version_after) {
  return version_after != version_before;
}

struct CreateCompensation {
  bool attempt_undo = false;
  bool detach_from_parent = false;
  bool queue_free = false;
};

inline CreateCompensation plan_create_compensation(bool committed,
                                                   bool node_alive,
                                                   bool has_parent) {
  return CreateCompensation{committed, node_alive && has_parent, node_alive};
}

struct DeleteCompensation {
  bool attempt_undo = false;
  bool restore_scene = false;
};

inline DeleteCompensation plan_delete_compensation(bool committed,
                                                   bool restored_by_undo,
                                                   bool node_alive) {
  return DeleteCompensation{committed, node_alive && !restored_by_undo};
}

} // namespace lifecycle_compensation
} // namespace composition
} // namespace game_develop_autopilot

#endif
