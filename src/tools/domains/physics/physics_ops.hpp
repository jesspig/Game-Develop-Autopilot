#ifndef GDA_PHYSICS_OPS_HPP
#define GDA_PHYSICS_OPS_HPP

#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace physics_ops {

struct PhysicsRidDomain {};

game_develop_autopilot::util::JsonValue handle_2d_space_get_direct_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_ray_cast(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_intersect_shape(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_intersect_point(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_body_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_body_set_mode(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_body_apply_force(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_body_apply_impulse(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_body_set_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_body_get_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_joint_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_area_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_area_set_monitorable(const game_develop_autopilot::util::JsonValue &args);

game_develop_autopilot::util::JsonValue handle_3d_space_get_direct_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_ray_cast(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_intersect_shape(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_intersect_point(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_set_mode(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_apply_force(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_apply_impulse(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_set_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_get_state(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_joint_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_area_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_area_set_monitorable(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_apply_torque(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_set_axis_lock(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue
handle_3d_body_add_collision_exception(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue
handle_3d_body_remove_collision_exception(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_joint_set_param(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_area_set_space_override(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_space_set_gravity(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_space_set_debug(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_soft_body_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_soft_body_set_mesh(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_shape_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_shape_set_data(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_add_shape(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_set_param(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_area_set_param(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_space_set_param(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_area_set_transform(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_3d_body_set_transform(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_shape_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_2d_shape_set_data(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_physics_node_get_rid(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_physics_query(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_resolve_object(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_body_bundle(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_collision_shape_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_collision_shape_assign(const game_develop_autopilot::util::JsonValue &args);

} // namespace physics_ops
} // namespace game_develop_autopilot

#endif
