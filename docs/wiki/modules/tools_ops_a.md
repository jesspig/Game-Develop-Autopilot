---
type: wiki
title: "域工具数据表（A 组）"
description: "按基线域名字母序 A 至 M 分组的 21 个域的工具、副作用与别名。"
tags: [wiki, tools-ops]
timestamp: 2026-12-15T00:20:20+08:00
resource: docs/wiki/modules/tools_ops_a.md
---

# 域工具数据表（A 组）：21 域 99 工具

分组约定：本页与 B 组页按基线域名字母序分组，A 组为首字母 A 起至 M 起的域，B 组为 N 起至尾的域。字母组界是本文档的分组约定，不按工具数划分；守卫只校验两组并集覆盖固定域集，不校验组界。

A 组含 21 个域：Analysis、Animation、Api、Audio、C#、Capture、Config、Debug、Debugger、Display、Docs、Editor、Game、GridMap、Group、Image、Input、InputMap、Log、Mesh、Monitor。固定域集为基线 `by_domain` 的 37 个键，本组 21 域与 B 组 16 域的并集恰为该域集，无重复无遗漏；同一工具不跨组重复出现。元工具与系统工具不在本组，其构成见注册页。计数方法为基线 `tools` 数组中按 `domain` 归属统计，本轮总计 99 个。

各域小节的表格中，工具列逐行列出工具名，副作用列写基线 `side_effect` 取值原文；别名列只列基线别名映射中存在且规范指向为该行工具的别名，无别名时留空。别名条目不重复计入工具总数。本页由 `bun devtools/render-tools-pages.ts` 从 `tests/data/tool_catalog_baseline.json` 生成，勿手改。

## Analysis（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `analyze_project` | None | `find_unused_resources` `trace_signal_flow` `validate_scene_file` |

## Animation（10）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `create_scene_animation_player` | WritesScene |  |
| `create_animation` | WritesScene |  |
| `remove_animation` | Destructive |  |
| `get_animation_list` | WritesScene |  |
| `create_animation_track` | WritesScene |  |
| `insert_animation_keyframe` | WritesScene |  |
| `remove_animation_track` | Destructive |  |
| `set_animation_track_bundle` | WritesScene |  |
| `animation_runtime` | ModifiesWindow |  |
| `animation_tree` | WritesScene | `add_animation_machine_state` `connect_animation_states` `create_scene_animation_tree` |

## Api（2）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `api_call` | None |  |
| `api_list` | None |  |

## Audio（5）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `audio_bus` | None | `add_audio_bus_effect` `get_audio_bus_count` `get_audio_bus_layout` `get_audio_bus_name` `set_audio_bus_bypass_effects` `set_audio_bus_layout` `set_audio_bus_mute` `set_audio_bus_solo` `set_audio_bus_volume_db` |
| `audio_player` | None | `get_audio_player_playback_position` `play_audio_player` `seek_audio_player` `set_audio_player_pitch_scale` `set_audio_player_volume_db` `stop_audio_player` |
| `audio_device` | None | `get_audio_device_inputs` `get_audio_device_outputs` `get_audio_input_devices` `set_audio_device_input` `set_audio_device_output` |
| `audio_capture` | None | `create_audiostream_wav` `start_audio_input_capture` `stop_audio_input_capture` |
| `remove_audio_bus_effect` | Destructive |  |

## C#（2）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `csharp_member` | CodeExecute | `csharp_call_method` `csharp_get_property` `csharp_list_members` `csharp_set_property` |
| `csharp_event` | CodeExecute | `csharp_subscribe_event` `csharp_unsubscribe_event` |

## Capture（2）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `capture_editor_viewport` | WritesFile | `capture_game_viewport` |
| `review_scene_visually` | WritesFile |  |

## Config（8）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_project_settings` | None | `has_project_settings` |
| `update_project_settings` | WritesConfig | `save_project_settings` `set_project_settings` |
| `get_editor_settings` | None | `has_editor_settings` |
| `update_editor_settings` | WritesConfig | `set_editor_settings` |
| `get_engine_state` | None | `get_engine_fps` `get_engine_frames_drawn` `get_engine_time_scale` `get_engine_version` |
| `update_engine_state` | ModifiesWindow | `set_engine_max_fps` `set_engine_time_scale` |
| `get_autoloads` | None | `get_autoload_list` |
| `update_autoloads` | WritesConfig | `add_autoload` `move_autoload` `remove_autoload` |

## Debug（6）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `print_debug_log` | None |  |
| `get_debug_stack` | None |  |
| `set_debug_physics_fps` | ModifiesWindow |  |
| `set_debug_visuals` | WritesConfig | `set_debug_collision_visual` `set_debug_navigation_visual` `set_debug_performance_visual` |
| `get_debug_info` | None | `get_debug_custom_monitor` `get_debug_custom_monitor_names` `get_debug_memory_usage` `get_debug_monitor` `get_debug_monitor_catalog` `get_debug_monitors` `get_debug_node_count` `get_debug_object_count` |
| `remove_debug_custom_monitor` | Destructive |  |

## Debugger（4）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_debugger_stream` | None | `get_debugger_errors` `get_debugger_log` `get_debugger_output` `get_debugger_session_info` |
| `debugger_breakpoints` | ModifiesWindow |  |
| `get_plugin_log` | None |  |
| `get_debugger_scene_tree` | None |  |

## Display（8）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_display_info` | None | `get_display_clipboard` `get_display_mouse_position` `get_display_screen_count` `get_display_screen_dpi` `get_display_screen_position` `get_display_screen_refresh_rate` `get_display_screen_size` `get_display_tts_voices` `get_display_window_rect` |
| `set_display_clipboard` | ModifiesWindow |  |
| `show_display_dialog` | ShowsAlert |  |
| `capture_display_screen` | None |  |
| `display_window` | ModifiesWindow | `create_display_window` `move_display_window_to_foreground` `request_display_window_attention` `set_display_window_flag` `set_display_window_mode` `set_display_window_position` `set_display_window_size` `set_display_window_title` |
| `display_mouse` | ModifiesWindow | `set_display_mouse_mode` `warp_display_mouse` |
| `display_tts` | ShowsAlert | `speak_display_tts` `stop_display_tts` |
| `delete_display_window` | Destructive |  |

## Docs（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_docs_class` | None | `find_docs_class` `get_docs_method` `get_docs_property` |

## Editor（16）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_editor_state` | None | `get_editor_edited_scene_root` `get_editor_selection` |
| `get_editor_ui` | None | `get_editor_ui_elements` `get_editor_viewport_geometry` `hit_test_editor_point` `scene_tree_items` |
| `get_editor_files` | None | `get_editor_file_system_status` `get_editor_file_system_tree` `scan_editor_file_system` |
| `editor_scene_control` | ModifiesWindow | `close_editor_scene` `create_editor_scene` `open_editor_scene` `play_editor_current_scene` `reload_editor_scene` `stop_editor_playing` |
| `save_editor_scene` | WritesFile | `save_editor_scene_as` `save_editor_scenes` |
| `editor_selection_set` | ModifiesWindow | `select_scene_tree_node` `set_editor_selection` |
| `editor_undo` | ModifiesWindow | `add_editor_undo_redo_do` `add_editor_undo_redo_undo` `commit_editor_undo_redo` `create_editor_undo_redo_action` |
| `script_editor` | ModifiesWindow |  |
| `editor_session` | ModifiesWindow |  |
| `editor_inspect` | ModifiesWindow | `inspect_editor_resource` |
| `editor_files` | ModifiesWindow |  |
| `editor_info` | ShowsAlert |  |
| `editor_ui_action` | ModifiesWindow | `click_editor_element` `run_editor_shortcut` `type_editor_element_text` |
| `editor_config` | WritesConfig | `set_editor_main_scene` `set_editor_plugin_enabled` |
| `build_csharp_assembly` | Process |  |
| `dotnet_environment` | Process |  |

## Game（9）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_game_state` | None | `get_game_input_status` `get_game_job` `get_game_status` |
| `get_game_ui` | None | `get_game_ui_elements` |
| `get_game_evidence` | None | `collect_game_evidence` `sample_game_property` `validate_game_ui_layout` |
| `game_script` | GameRuntime | `execute_game_script` `start_game_job` |
| `game_input` | GameRuntime | `queue_game_input` `sequence_game_inputs` `wait_game_input` |
| `click_game_ui_element` | GameRuntime |  |
| `reload_game_scripts` | GameRuntime |  |
| `set_game_locale` | GameRuntime |  |
| `get_game_localization` | None | `get_game_locale` `get_translation_list` `translate_text` |

## GridMap（4）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `create_gridmap` | WritesScene |  |
| `create_meshlibrary_item` | WritesFile |  |
| `set_gridmap_cells` | WritesScene | `fill_gridmap_box` `set_gridmap_cell` |
| `get_gridmap_used_cells` | None |  |

## Group（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `node_group` | WritesScene | `add_group_node` `remove_group_node` |

## Image（4）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `image_edit` | None |  |
| `image_pixel` | None |  |
| `image_save` | WritesFile |  |
| `texture_gen` | None |  |

## Input（6）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_input_state` | None | `is_input_action_just_pressed` `is_input_action_pressed` |
| `input_action` | ModifiesWindow | `press_input_action` `release_input_action` |
| `input_key` | ModifiesWindow | `press_input_key` `release_input_key` |
| `input_mouse` | ModifiesWindow | `click_input_mouse` `drag_input_mouse` `move_input_mouse` `press_input_mouse_button` `release_input_mouse_button` `scroll_input_mouse` |
| `input_text` | ModifiesWindow | `type_input_text` |
| `input_gamepad` | ModifiesWindow | `start_input_gamepad_vibration` `stop_input_gamepad_vibration` |

## InputMap（4）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_input_map` | None | `get_input_map_actions` `has_input_map_action` |
| `set_input_map_action` | WritesConfig | `add_input_map_action` `add_input_map_action_event` `set_input_map_action_bundle` `set_input_map_action_deadzone` |
| `erase_input_map` | WritesConfig | `erase_input_map_action` `erase_input_map_action_event` |
| `save_input_map` | WritesConfig |  |

## Log（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `get_game_log_entries` | None |  |

## Mesh（4）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `mesh_surface` | None |  |
| `mesh_inspect` | None |  |
| `multimesh` | None |  |
| `multimesh_instance` | WritesScene |  |

## Monitor（1）

| 工具 | 副作用 | 别名 |
| --- | --- | --- |
| `game_monitor` | WritesFile |  |
