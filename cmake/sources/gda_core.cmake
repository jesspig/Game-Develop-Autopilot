# ====================================================================
# game-develop-autopilot 插件核心源文件清单（add_library 目标 game-develop-autopilot）
#
# 由根 CMakeLists.txt include 后展开为 ${GDA_CORE_SOURCES}。
# 路径相对仓库根（add_library 在根目录调用，相对路径按根解析）。
#
# 并行子任务分支请勿改本文件：新增编译单元登记到 cmake/sources/ 下
# 对应的分支清单（api_core / api_contract / api_storage /
# api_transport / api_cli），避免归并冲突。
# ====================================================================
set(GDA_CORE_SOURCES
    src/main.cpp
    src/composition/program.cpp
    src/composition/engine.cpp
    src/composition/managed.cpp
    src/composition/reflection.cpp
    src/composition/lifecycle.cpp
    src/composition/scripting.cpp
    src/core/mode_detector.cpp
    src/core/observability/log_system.cpp
    src/core/observability/log_persist.cpp
    src/core/resource_registry.cpp
    src/core/scene_dirty_tracker.cpp
    src/core/server_context.cpp
    src/core/plugin_config.cpp
    src/core/export_guard.cpp
    src/core/editor_readiness.cpp
    src/core/editor_coords.cpp
    src/core/observability/trace_recorder.cpp
    src/core/observability/sanitize_policy.cpp
    src/core/observability/monitor.cpp
    src/core/observability/monitor_env.cpp
    src/core/observability/perf_sampler.cpp
    src/core/storage/gda_home.cpp
    src/core/storage/project_store.cpp
    src/core/storage/instance_registry.cpp
    src/runtime/game_bridge.cpp
    src/runtime/game_bridge_input.cpp
    src/runtime/game_bridge_eval.cpp
    src/runtime/game_bridge_verify.cpp
    src/runtime/runtime_ops.cpp
    src/composition/runtime.cpp
    src/runtime/debugger_access.cpp
    src/runtime/debugger_ops.cpp
    src/util/bm25_index.cpp
    src/util/variant_json.cpp
    src/util/skill_gen.cpp
    src/util/skill_content_generated.cpp
    src/util/error_util.cpp
    src/util/readback_util.cpp
    src/util/scene_verify.cpp
    src/ui/gda_log_dock.cpp
    src/core/observability/game_monitor.cpp
  src/core/observability/monitor_analysis.cpp)

set(GDA_CORE_OBSERVABILITY_JOURNAL_SOURCES
    src/core/observability/operation_log.cpp
    src/core/observability/editor_output_log.cpp
    src/core/observability/debugger_run_log.cpp)
list(APPEND GDA_CORE_SOURCES ${GDA_CORE_OBSERVABILITY_JOURNAL_SOURCES})
