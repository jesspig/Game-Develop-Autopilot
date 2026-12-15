---
type: wiki
title: "域工具数据表（B 组）"
description: "按基线域名字母序 N 起分组的 16 个域的工具、副作用与别名。"
tags: [wiki, tools-ops]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/tools_ops_b.md
---

# 域工具数据表（B 组）：16 域 150 工具

分组约定：本页与 A 组页按基线域名字母序分组，A 组为首字母 A 起至 M 起的域，B 组为 N 起至尾的域。字母组界是本文档的分组约定，不按工具数划分；守卫只校验两组并集覆盖固定域集，不校验组界。

B 组含 16 个域：Nav、OS、Physics、Properties、Render、Resources、Scene、SceneTree、Scripts、SpriteFrames、Testing、Text、Theme、TileMap、Tileset、Tween。固定域集为基线 `by_domain` 的 37 个键，本组 16 域与 A 组 21 域的并集恰为该域集，无重复无遗漏；同一工具不跨组重复出现。元工具与系统工具不在本组，其构成见注册页。计数方法为基线 `tools` 数组中按 `domain` 归属统计，本轮总计 150 个。

各域小节的表格中，工具列逐行列出工具名，副作用列写基线 `side_effect` 取值原文；别名列只列基线别名映射中存在且规范指向为该行工具的别名，无别名时留空。别名条目不重复计入工具总数。本页由 `bun devtools/render-tools-pages.ts` 从 `tests/data/tool_catalog_baseline.json` 生成，勿手改。

## Nav（14）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `create_nav_2d_map` | None |  |
| `create_nav_2d_region` | None |  |
| `create_nav_2d_agent` | None |  |
| `set_nav_2d_agent_velocity` | None |  |
| `create_nav_3d_map` | None |  |
| `set_nav_3d_map_cell_size` | None |  |
| `create_nav_3d_region` | None |  |
| `set_nav_3d_region_navigation_mesh` | None |  |
| `create_nav_3d_agent` | None |  |
| `set_nav_3d_agent_velocity` | None |  |
| `create_nav_3d_obstacle` | None |  |
| `nav_query` | None | `get_nav_2d_map_path` `get_nav_3d_agent_state` `get_nav_3d_map_closest_point_to_segment` `get_nav_3d_map_path` |
| `bake_navigation_mesh` | None |  |
| `astar_path` | None |  |

## OS（12）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `os_process` | Process | `create_os_process` `execute_os_process` `kill_os_process` |
| `os_environment` | Process | `get_os_environment` `set_os_environment` |
| `os_time` | None | `get_os_datetime` `get_os_unix_time` |
| `os_system_info` | None | `get_os_locale` `get_os_system_fonts` `get_os_system_info` |
| `get_os_unique_id` | None |  |
| `get_os_user_data_dir` | None |  |
| `os_file_text` | None | `find_in_files` `read_file` |
| `os_file_write` | WritesFile | `copy_file` `ensure_directory` `move_os_file_to_trash` `write_file` |
| `os_file_manager` | None | `get_file_info` `list_directory` |
| `create_csharp_script` | WritesFile |  |
| `open_os_path` | Process |  |
| `show_os_alert` | ShowsAlert |  |

## Physics（46）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_physics_2d_space_direct_state` | None |  |
| `physics_query` | None | `intersect_physics_2d_point` `intersect_physics_2d_ray` `intersect_physics_2d_shape` `intersect_physics_3d_point` `intersect_physics_3d_ray` `intersect_physics_3d_shape` |
| `create_physics_2d_body` | None |  |
| `set_physics_2d_body_mode` | None |  |
| `apply_physics_2d_body_force` | None |  |
| `apply_physics_2d_body_impulse` | None |  |
| `set_physics_2d_body_state` | None |  |
| `get_physics_2d_body_state` | None |  |
| `create_physics_2d_joint` | None |  |
| `create_physics_2d_area` | None |  |
| `set_physics_2d_area_monitorable` | None |  |
| `create_physics_2d_circle_shape` | None |  |
| `set_physics_2d_shape_data` | None |  |
| `get_physics_3d_space_direct_state` | None |  |
| `create_physics_3d_body` | None |  |
| `set_physics_3d_body_mode` | None |  |
| `apply_physics_3d_body_force` | None |  |
| `apply_physics_3d_body_impulse` | None |  |
| `set_physics_3d_body_state` | None |  |
| `get_physics_3d_body_state` | None |  |
| `create_physics_3d_joint` | None |  |
| `create_physics_3d_area` | None |  |
| `set_physics_3d_area_monitorable` | None |  |
| `apply_physics_3d_body_torque` | None |  |
| `set_physics_3d_body_axis_lock` | None |  |
| `add_physics_3d_body_collision_exception` | None |  |
| `remove_physics_3d_body_collision_exception` | None |  |
| `set_physics_3d_joint_param` | None |  |
| `set_physics_3d_area_space` | None |  |
| `set_physics_3d_space_solver_iterations` | None |  |
| `set_physics_3d_space_solver_params` | None |  |
| `create_physics_3d_soft_body` | None |  |
| `set_physics_3d_soft_body_mesh` | None |  |
| `create_physics_3d_sphere_shape` | None |  |
| `set_physics_3d_shape_data` | None |  |
| `add_physics_3d_body_shape` | None |  |
| `set_physics_3d_body_param` | None |  |
| `set_physics_3d_area_param` | None |  |
| `set_physics_3d_space_param` | None |  |
| `set_physics_3d_area_transform` | None |  |
| `set_physics_3d_body_transform` | None |  |
| `get_physics_node_rid` | None |  |
| `get_debug_object_info` | None |  |
| `set_physics_body_bundle` | WritesFile |  |
| `create_collision_shape` | WritesFile |  |
| `assign_collision_shape` | WritesScene |  |

## Properties（6）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `property_get` | None |  |
| `property_set` | WritesScene | `set_properties_batch` |
| `property_get_list` | None |  |
| `signal_connect` | WritesScene |  |
| `signal_disconnect` | WritesScene |  |
| `set_node_transform` | WritesScene |  |

## Render（29）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `render_environment` | None |  |
| `render_instance` | None | `set_render_instance_layer_mask` `set_render_instance_visible` |
| `render_viewport` | None | `create_render_viewport` `set_render_viewport_clear_mode` `set_render_viewport_size` |
| `render_camera` | None | `create_render_camera` `set_render_camera_orthogonal` `set_render_camera_perspective` `set_render_camera_transform` |
| `render_canvas_item` | None | `add_render_canvas_item_circle` `add_render_canvas_item_line` `add_render_canvas_item_rect` `add_render_canvas_item_texture_rect` `create_render_canvas_item` `set_render_canvas_item_transform` `set_render_canvas_item_visible` |
| `render_light` | None | `create_render_light` `set_render_light_color` `set_render_light_param` |
| `render_particles` | WritesFile | `create_render_particles` `restart_render_particles` `set_render_particles_emitting` `set_render_particles_lifetime` |
| `render_material` | None | `set_render_material_param` |
| `render_shader` | None | `set_render_shader_code` `set_render_shader_parameter_global` |
| `render_sky` | None | `set_render_sky_material` |
| `render_fog_volume` | None | `create_render_fog_volume` `set_render_fog_volume_shape` |
| `render_decal` | None |  |
| `render_reflection_probe` | None |  |
| `render_mesh` | None | `add_render_mesh_surface` `create_render_mesh` `set_render_mesh_surface_material` |
| `render_texture` | None | `create_render_texture_from_image` |
| `render_inspect` | None |  |
| `free_render_rid` | Destructive |  |
| `create_render_scenario` | None |  |
| `set_render_scenario_environment` | None |  |
| `get_render_canvas_item_rid` | None |  |
| `find_render_node_from_rid` | None |  |
| `create_render_material` | None |  |
| `create_render_shader` | None |  |
| `create_render_sky` | None |  |
| `create_render_reflection_probe` | None |  |
| `create_render_decal` | None |  |
| `restart_particles` | WritesScene |  |
| `set_particles_params` | WritesScene |  |
| `get_particles_state` | None |  |

## Resources（10）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `resource_load` | None | `get_resource_load_threaded` `get_resource_load_threaded_status` `load_resource` `load_resource_threaded` `load_script` `reload_resource` |
| `resource_query` | None | `get_curve_baked_points` `get_resource_dependencies` `get_resource_dir_files` `get_resource_extensions` `get_resource_references` `get_resource_type` `get_resource_types` `get_resource_uid` `has_resource` `has_resource_dependency` |
| `resource_create` | None | `create_array_mesh` `create_curve_resource` `create_primitive_mesh` `create_resource` `duplicate_resource` `set_curve_points` |
| `resource_mesh` | WritesFile | `set_mesh_surface_material` |
| `resource_property` | WritesFile | `get_resource_property` `set_resource_property` |
| `resource_file` | WritesFile | `copy_resource_file` `create_directory` `move_resource_file` `remove_resource_file` `rename_resource_file` |
| `resource_save` | WritesFile | `save_resource` |
| `resource_uid_set` | WritesFile | `set_resource_uid` |
| `resource_import` | WritesFile | `reimport_resource_files` `set_resource_import_options` |
| `assign_mesh_to_instance` | WritesScene |  |

## Scene（7）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `create_scene_node` | WritesScene | `build_nodes_from_spec` `create_path_node` `instantiate_scene` `spawn_node_bundle` |
| `edit_scene_node` | WritesScene | `advance_path_follow` `rename_scene_node` `reparent_node` |
| `delete_scene_node` | Destructive |  |
| `pack_scene` | WritesFile |  |
| `get_scene_tree` | None | `get_scene_node_screen_rect` `get_scene_snapshot` `has_group_node` `verify_scene_saved` |
| `scene_camera` | WritesScene | `focus_camera_on_node` `set_camera_params` |
| `get_camera_view_rect` | None |  |

## SceneTree（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `game_scene_tree` | GameRuntime | `call_scene_tree_group` `create_scene_tree_timer` `get_scene_tree_nodes_in_group` `is_scene_tree_paused` `notify_scene_tree_group` `reload_scene_tree_current_scene` `set_scene_tree_debug_collisions_hint` `set_scene_tree_pause` |

## Scripts（10）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `execute_script` | CodeExecute |  |
| `create_script` | WritesFile |  |
| `patch_script` | WritesFile |  |
| `attach_script_to_node` | WritesScene |  |
| `detach_script_from_node` | WritesScene |  |
| `get_script_property` | None |  |
| `set_script_property` | WritesScene |  |
| `call_script_node` | None |  |
| `reload_script` | None |  |
| `get_script_property_list` | None |  |

## SpriteFrames（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `update_spriteframes` | None | `add_spriteframes_animation` `add_spriteframes_frame` `create_spriteframes` |

## Testing（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `run_gdscript_tests` | CodeExecute | `run_gdscript_test_files` |

## Text（3）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `font` | None | `create_text_font` `get_text_font_system_path` `set_text_font_antialiasing` `set_text_font_data` `set_text_font_hinting` |
| `shaped_text` | None | `add_shaped_text_string` `create_shaped_text` `get_shaped_text_size` |
| `text_query` | None | `has_text_feature` `is_text_locale_right_to_left` |

## Theme（3）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_theme_info` | None |  |
| `update_theme` | WritesFile | `create_theme_resource` `set_theme_color` `set_theme_constant` `set_theme_font_size` `set_theme_item_bundle` `set_theme_stylebox_flat` |
| `update_control_layout` | WritesScene | `apply_theme_to_control` `set_control_anchor_preset` `set_control_layout` |

## TileMap（3）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `create_tilemap` | WritesScene |  |
| `set_tilemap_cells` | WritesScene | `fill_tilemap_rect` `set_tilemap_cell` |
| `create_tilemap_tileset` | None |  |

## Tileset（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `update_tileset` | None | `add_tilemap_atlas_source` `add_tilemap_physics_layer` `set_tilemap_tile_collision` |

## Tween（3）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `game_tween` | GameRuntime | `control_game_tween` `create_game_tween` |
| `get_game_tween_list` | None |  |
| `tween_editor_property` | WritesScene |  |
