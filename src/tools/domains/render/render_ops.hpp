#ifndef GDA_RENDER_OPS_HPP
#define GDA_RENDER_OPS_HPP

#include <cstdint>
#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace render_ops {

struct RenderRidDomain {};

game_develop_autopilot::util::JsonValue handle_environment_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_instance_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_viewport_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_camera_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_light_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_particles_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_material_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_shader_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_sky_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_fog_volume_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_decal_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_reflection_probe_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mesh_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_texture_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_inspect_action(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_free_rid(const game_develop_autopilot::util::JsonValue &args);
void forget_environment_state(int64_t rid_id);

game_develop_autopilot::util::JsonValue handle_canvas_item_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_draw_rect(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_draw_circle(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_draw_texture(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_draw_line(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_set_transform(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_set_visible(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_scenario_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_scenario_set_environment(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_camera_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_camera_set_transform(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_camera_set_perspective(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_camera_set_orthogonal(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_light_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_light_set_param(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_light_set_color(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mesh_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mesh_add_surface(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_mesh_set_material(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_material_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_material_set_param(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_viewport_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_viewport_set_size(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_viewport_set_clear_mode(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_particle_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_fog_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_shader_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_texture_create_2d(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_shader_set_code(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_environment_set_glow(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_environment_set_ssr(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_environment_set_tonemap(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_environment_set_sdfgi(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue
handle_environment_set_volumetric_fog(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_sky_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_sky_set_material(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_particles_set_emitting(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_particles_restart(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_particles_set_lifetime(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_reflection_probe_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_decal_create(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_fog_volume_set_shape(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_instance_set_visible(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_instance_set_layer_mask(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_global_shader_parameter_set(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_canvas_item_get_rid(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_resolve_rid(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_node_particles_restart(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_node_particles_set_params(const game_develop_autopilot::util::JsonValue &args);
game_develop_autopilot::util::JsonValue handle_node_particles_get_state(const game_develop_autopilot::util::JsonValue &args);

} // namespace render_ops
} // namespace game_develop_autopilot

#endif
