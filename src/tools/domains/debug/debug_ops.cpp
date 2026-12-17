#include "tools/domains/debug/debug_ops.hpp"
#include "core/observability/log_system.hpp"
#include "util/error_util.hpp"
#include "util/input_guards.hpp"
#include "util/variant_json.hpp"
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_settings.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/performance.hpp>
#include <godot_cpp/classes/script_backtrace.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <string>

namespace game_develop_autopilot {
namespace debug_ops {

namespace {

struct MonitorInfo {
  const char *name;
  const char *type;
};

constexpr int64_t kMonitorMemoryStatic = 4;
constexpr int64_t kMonitorObjectCount = 7;
constexpr int64_t kMonitorNodeCount = 9;

static const MonitorInfo s_monitors[] = {
    {"time/fps", "time"},
    {"time/process", "time"},
    {"time/physics_process", "time"},
    {"time/navigation_process", "time"},
    {"memory/static", "memory"},
    {"memory/static_max", "memory"},
    {"memory/message_buffer_max", "memory"},
    {"object/count", "quantity"},
    {"object/resource_count", "quantity"},
    {"object/node_count", "quantity"},
    {"object/orphan_node_count", "quantity"},
    {"render/total_objects_in_frame", "quantity"},
    {"render/total_primitives_in_frame", "quantity"},
    {"render/total_draw_calls_in_frame", "quantity"},
    {"render/video_mem_used", "memory"},
    {"render/texture_mem_used", "memory"},
    {"render/buffer_mem_used", "memory"},
    {"physics/2d/active_objects", "quantity"},
    {"physics/2d/collision_pairs", "quantity"},
    {"physics/2d/island_count", "quantity"},
    {"physics/3d/active_objects", "quantity"},
    {"physics/3d/collision_pairs", "quantity"},
    {"physics/3d/island_count", "quantity"},
    {"audio/output_latency", "time"},
    {"navigation/active_maps", "quantity"},
    {"navigation/region_count", "quantity"},
    {"navigation/agent_count", "quantity"},
    {"navigation/link_count", "quantity"},
    {"navigation/polygon_count", "quantity"},
    {"navigation/edge_count", "quantity"},
    {"navigation/edge_merge_count", "quantity"},
    {"navigation/edge_connection_count", "quantity"},
    {"navigation/edge_free_count", "quantity"},
    {"navigation/obstacle_count", "quantity"},
    {"pipeline/compilations_canvas", "quantity"},
    {"pipeline/compilations_mesh", "quantity"},
    {"pipeline/compilations_surface", "quantity"},
    {"pipeline/compilations_draw", "quantity"},
    {"pipeline/compilations_specialization", "quantity"},
    {"navigation/2d/active_maps", "quantity"},
    {"navigation/2d/region_count", "quantity"},
    {"navigation/2d/agent_count", "quantity"},
    {"navigation/2d/link_count", "quantity"},
    {"navigation/2d/polygon_count", "quantity"},
    {"navigation/2d/edge_count", "quantity"},
    {"navigation/2d/edge_merge_count", "quantity"},
    {"navigation/2d/edge_connection_count", "quantity"},
    {"navigation/2d/edge_free_count", "quantity"},
    {"navigation/2d/obstacle_count", "quantity"},
    {"navigation/3d/active_maps", "quantity"},
    {"navigation/3d/region_count", "quantity"},
    {"navigation/3d/agent_count", "quantity"},
    {"navigation/3d/link_count", "quantity"},
    {"navigation/3d/polygon_count", "quantity"},
    {"navigation/3d/edge_count", "quantity"},
    {"navigation/3d/edge_merge_count", "quantity"},
    {"navigation/3d/edge_connection_count", "quantity"},
    {"navigation/3d/edge_free_count", "quantity"},
    {"navigation/3d/obstacle_count", "quantity"},
};

} // namespace

game_develop_autopilot::util::JsonValue handle_print(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "print_debug_log called");
  auto *mp = args.Find("message");
  if (!mp || !mp->IsString()) {
    return util::error_json("missing required parameter: message");
  }
  std::string msg = mp->GetString();
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools, msg);
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = game_develop_autopilot::util::JsonValue("ok");
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "print_debug_log completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_print_stack(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_stack called");
  auto *ivp = args.Find("include_variables");
  bool include_vars = ivp && ivp->IsBool() ? ivp->GetBool() : false;
  auto *engine = godot::Engine::get_singleton();
  if (!engine) {
    return util::error_json("Engine not available");
  }
  auto traces = engine->capture_script_backtraces(include_vars);
  game_develop_autopilot::util::JsonValue result_arr(game_develop_autopilot::util::JsonValue::array_tag);
  for (int i = 0; i < traces.size(); i++) {
    auto *bt = godot::Object::cast_to<godot::ScriptBacktrace>(traces[i]);
    if (!bt)
      continue;
    game_develop_autopilot::util::JsonValue entry(game_develop_autopilot::util::JsonValue::object_tag);
    entry["language"] = game_develop_autopilot::util::JsonValue(util::to_std(bt->get_language_name()));
    int frame_count = bt->get_frame_count();
    entry["frame_count"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(frame_count));
    game_develop_autopilot::util::JsonValue frames(game_develop_autopilot::util::JsonValue::array_tag);
    for (int f = 0; f < frame_count; f++) {
      game_develop_autopilot::util::JsonValue frame(game_develop_autopilot::util::JsonValue::object_tag);
      frame["function"] = game_develop_autopilot::util::JsonValue(util::to_std(bt->get_frame_function(f)));
      frame["file"] = game_develop_autopilot::util::JsonValue(util::to_std(bt->get_frame_file(f)));
      frame["line"] =
          game_develop_autopilot::util::JsonValue(static_cast<int64_t>(bt->get_frame_line(f)));
      frames.PushBack(std::move(frame));
    }
    entry["frames"] = std::move(frames);
    if (include_vars) {
      int gvc = bt->get_global_variable_count();
      game_develop_autopilot::util::JsonValue globals(game_develop_autopilot::util::JsonValue::array_tag);
      for (int g = 0; g < gvc; g++) {
        game_develop_autopilot::util::JsonValue gv(game_develop_autopilot::util::JsonValue::object_tag);
        gv["name"] = game_develop_autopilot::util::JsonValue(util::to_std(bt->get_global_variable_name(g)));
        globals.PushBack(std::move(gv));
      }
      entry["global_variables"] = std::move(globals);
      game_develop_autopilot::util::JsonValue locals_arr(game_develop_autopilot::util::JsonValue::array_tag);
      for (int f = 0; f < frame_count; f++) {
        int lvc = bt->get_local_variable_count(f);
        game_develop_autopilot::util::JsonValue frame_locals(game_develop_autopilot::util::JsonValue::array_tag);
        for (int l = 0; l < lvc; l++) {
          game_develop_autopilot::util::JsonValue lv(game_develop_autopilot::util::JsonValue::object_tag);
          lv["name"] =
              game_develop_autopilot::util::JsonValue(util::to_std(bt->get_local_variable_name(f, l)));
          frame_locals.PushBack(std::move(lv));
        }
        locals_arr.PushBack(std::move(frame_locals));
      }
      entry["local_variables"] = std::move(locals_arr);
      game_develop_autopilot::util::JsonValue members_arr(game_develop_autopilot::util::JsonValue::array_tag);
      for (int f = 0; f < frame_count; f++) {
        int mvc = bt->get_member_variable_count(f);
        game_develop_autopilot::util::JsonValue frame_members(game_develop_autopilot::util::JsonValue::array_tag);
        for (int m = 0; m < mvc; m++) {
          game_develop_autopilot::util::JsonValue mv(game_develop_autopilot::util::JsonValue::object_tag);
          mv["name"] =
              game_develop_autopilot::util::JsonValue(util::to_std(bt->get_member_variable_name(f, m)));
          frame_members.PushBack(std::move(mv));
        }
        members_arr.PushBack(std::move(frame_members));
      }
      entry["member_variables"] = std::move(members_arr);
    }
    result_arr.PushBack(std::move(entry));
  }
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = std::move(result_arr);
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_stack completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_set_physics_fps(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_physics_fps called");
  auto *fp = args.Find("fps");
  if (!fp || !fp->IsNumber()) {
    return util::error_json("missing required parameter: fps (integer)");
  }
  int64_t fps =
      fp->IsDouble() ? static_cast<int64_t>(fp->GetDouble()) : fp->GetInt();
  if (!util::physics_fps_is_valid(fps)) {
    game_develop_autopilot::util::JsonValue e(game_develop_autopilot::util::JsonValue::object_tag);
    e["error"] = game_develop_autopilot::util::JsonValue("invalid parameter: fps must be between " +
                                std::to_string(util::kMinPhysicsFps) + " and " +
                                std::to_string(util::kMaxPhysicsFps));
    return e;
  }
  auto *engine = godot::Engine::get_singleton();
  if (!engine) {
    return util::error_json("Engine not available");
  }
  engine->set_physics_ticks_per_second(static_cast<int32_t>(fps));
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = game_develop_autopilot::util::JsonValue("ok");
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_physics_fps completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_collision_debug(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_collision_visual called");
  auto *ep = args.Find("enabled");
  if (!ep || !ep->IsBool()) {
    return util::error_json("missing required parameter: enabled (bool)");
  }
  bool enabled = ep->GetBool();
  auto *editor = godot::EditorInterface::get_singleton();
  if (!editor) {
    return util::error_json("EditorInterface not available");
  }
  auto es = editor->get_editor_settings();
  if (es.is_null()) {
    return util::error_json("EditorSettings not available");
  }
  es->set_project_metadata("debug_options", "run_debug_collisions",
                           godot::Variant(enabled));
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = game_develop_autopilot::util::JsonValue("ok");
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_collision_visual completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_navigation_debug(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_navigation_visual called");
  auto *ep = args.Find("enabled");
  if (!ep || !ep->IsBool()) {
    return util::error_json("missing required parameter: enabled (bool)");
  }
  bool enabled = ep->GetBool();
  auto *editor = godot::EditorInterface::get_singleton();
  if (!editor) {
    return util::error_json("EditorInterface not available");
  }
  auto es = editor->get_editor_settings();
  if (es.is_null()) {
    return util::error_json("EditorSettings not available");
  }
  es->set_project_metadata("debug_options", "run_debug_navigation",
                           godot::Variant(enabled));
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = game_develop_autopilot::util::JsonValue("ok");
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_navigation_visual completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_performance_debug(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_performance_visual called");
  auto *ep = args.Find("enabled");
  if (!ep || !ep->IsBool()) {
    return util::error_json("missing required parameter: enabled (bool)");
  }
  bool enabled = ep->GetBool();
  auto *editor = godot::EditorInterface::get_singleton();
  if (!editor) {
    return util::error_json("EditorInterface not available");
  }
  auto es = editor->get_editor_settings();
  if (es.is_null()) {
    return util::error_json("EditorSettings not available");
  }
  es->set_project_metadata("debug_options", "run_debug_performance",
                           godot::Variant(enabled));
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = game_develop_autopilot::util::JsonValue("ok");
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_performance_visual completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_get_all_monitors(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_monitors called");
  auto *perf = godot::Performance::get_singleton();
  if (!perf) {
    return util::error_json("Performance singleton not available");
  }
  const int count =
      static_cast<int>(sizeof(s_monitors) / sizeof(s_monitors[0]));
  const game_develop_autopilot::util::JsonValue *catalog_p = args.Find("catalog");
  if (catalog_p != nullptr && !catalog_p->IsBool()) {
    return util::error_json("invalid parameter: catalog must be a boolean");
  }
  if (catalog_p != nullptr && catalog_p->GetBool()) {
    game_develop_autopilot::util::JsonValue arr(game_develop_autopilot::util::JsonValue::array_tag);
    for (int i = 0; i < count; i++) {
      game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
      item["id"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(i));
      item["name"] = game_develop_autopilot::util::JsonValue(s_monitors[i].name);
      item["type"] = game_develop_autopilot::util::JsonValue(s_monitors[i].type);
      arr.PushBack(std::move(item));
    }
    game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
    r["result"] = std::move(arr);
    LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                              "get_debug_monitors completed");
    return r;
  }
  const game_develop_autopilot::util::JsonValue *ids_p = args.Find("ids");
  if (ids_p != nullptr) {
    if (!ids_p->IsArray()) {
      return util::error_json("invalid parameter: ids must be an array of integers");
    }
    game_develop_autopilot::util::JsonValue arr(game_develop_autopilot::util::JsonValue::array_tag);
    for (const auto &value : ids_p->GetArray()) {
      int64_t monitor_id = 0;
      if (value.IsInt()) {
        monitor_id = value.GetInt();
      } else if (value.IsDouble()) {
        monitor_id = static_cast<int64_t>(value.GetDouble());
      } else {
        return util::error_json("invalid parameter: ids entries must be integers");
      }
      if (monitor_id < 0 || monitor_id >= count) {
        game_develop_autopilot::util::JsonValue e(game_develop_autopilot::util::JsonValue::object_tag);
        e["error"] = game_develop_autopilot::util::JsonValue("monitor id out of range: " +
                                    std::to_string(monitor_id));
        return e;
      }
      game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
      item["id"] = game_develop_autopilot::util::JsonValue(monitor_id);
      item["name"] = game_develop_autopilot::util::JsonValue(s_monitors[monitor_id].name);
      item["type"] = game_develop_autopilot::util::JsonValue(s_monitors[monitor_id].type);
      item["value"] = game_develop_autopilot::util::JsonValue(perf->get_monitor(
          static_cast<godot::Performance::Monitor>(monitor_id)));
      arr.PushBack(std::move(item));
    }
    game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
    r["result"] = std::move(arr);
    LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                              "get_debug_monitors completed");
    return r;
  }
  bool include_custom = false;
  if (const game_develop_autopilot::util::JsonValue *custom_p = args.Find("include_custom")) {
    if (!custom_p->IsBool()) {
      return util::error_json("invalid parameter: include_custom must be a boolean");
    }
    include_custom = custom_p->GetBool();
  }
  game_develop_autopilot::util::JsonValue monitors(game_develop_autopilot::util::JsonValue::array_tag);
  for (int i = 0; i < count; i++) {
    game_develop_autopilot::util::JsonValue item(game_develop_autopilot::util::JsonValue::object_tag);
    item["name"] = game_develop_autopilot::util::JsonValue(s_monitors[i].name);
    item["type"] = game_develop_autopilot::util::JsonValue(s_monitors[i].type);
    item["value"] = game_develop_autopilot::util::JsonValue(perf->get_monitor(
        static_cast<godot::Performance::Monitor>(i)));
    monitors.PushBack(std::move(item));
  }
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  if (include_custom) {
    game_develop_autopilot::util::JsonValue names(game_develop_autopilot::util::JsonValue::array_tag);
    auto custom_names = perf->get_custom_monitor_names();
    for (int i = 0; i < custom_names.size(); i++) {
      names.PushBack(game_develop_autopilot::util::JsonValue(util::to_std(custom_names[i])));
    }
    game_develop_autopilot::util::JsonValue result_obj(game_develop_autopilot::util::JsonValue::object_tag);
    result_obj["monitors"] = std::move(monitors);
    result_obj["custom_names"] = std::move(names);
    r["result"] = std::move(result_obj);
  } else {
    r["result"] = std::move(monitors);
  }
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_monitors completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_remove_custom_monitor(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "remove_debug_custom_monitor called");
  auto *id_p = args.Find("id");
  if (!id_p || !id_p->IsString()) {
    return util::error_json("missing required parameter: id");
  }
  auto *perf = godot::Performance::get_singleton();
  if (!perf) {
    return util::error_json("Performance singleton not available");
  }
  perf->remove_custom_monitor(godot::StringName(id_p->GetString().c_str()));
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = game_develop_autopilot::util::JsonValue("ok");
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "remove_debug_custom_monitor completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_get_custom_monitor(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_custom_monitor called");
  auto *id_p = args.Find("id");
  if (!id_p || !id_p->IsString()) {
    return util::error_json("missing required parameter: id");
  }
  auto *perf = godot::Performance::get_singleton();
  if (!perf) {
    return util::error_json("Performance singleton not available");
  }
  auto val =
      perf->get_custom_monitor(godot::StringName(id_p->GetString().c_str()));
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["result"] = VariantJson::serialize(val);
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_custom_monitor completed");
  return r;
}

game_develop_autopilot::util::JsonValue handle_get_info(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "get_debug_info called");
  auto *ap = args.Find("action");
  if (!ap || !ap->IsString()) {
    return util::error_json("missing required parameter: action");
  }
  const std::string action = ap->GetString();
  if (action == "monitors") {
    return handle_get_all_monitors(args);
  }
  if (action == "catalog") {
    game_develop_autopilot::util::JsonValue call_args(game_develop_autopilot::util::JsonValue::object_tag);
    call_args["catalog"] = game_develop_autopilot::util::JsonValue(true);
    return handle_get_all_monitors(call_args);
  }
  if (action == "custom") {
    const game_develop_autopilot::util::JsonValue *id = args.Find("id");
    if (id != nullptr && id->IsString()) {
      return handle_get_custom_monitor(args);
    }
    game_develop_autopilot::util::JsonValue call_args(game_develop_autopilot::util::JsonValue::object_tag);
    call_args["include_custom"] = game_develop_autopilot::util::JsonValue(true);
    return handle_get_all_monitors(call_args);
  }
  int64_t monitor_id = -1;
  if (action == "object") {
    monitor_id = kMonitorObjectCount;
  } else if (action == "node") {
    monitor_id = kMonitorNodeCount;
  } else if (action == "memory") {
    monitor_id = kMonitorMemoryStatic;
  } else {
    game_develop_autopilot::util::JsonValue e(game_develop_autopilot::util::JsonValue::object_tag);
    e["error"] = game_develop_autopilot::util::JsonValue(
        "unknown action '" + action +
        "': expected monitors, catalog, custom, object, node or memory");
    return e;
  }
  game_develop_autopilot::util::JsonValue call_args(game_develop_autopilot::util::JsonValue::object_tag);
  game_develop_autopilot::util::JsonValue ids(game_develop_autopilot::util::JsonValue::array_tag);
  ids.PushBack(game_develop_autopilot::util::JsonValue(monitor_id));
  call_args["ids"] = std::move(ids);
  game_develop_autopilot::util::JsonValue monitors = handle_get_all_monitors(call_args);
  const game_develop_autopilot::util::JsonValue *arr = monitors.Find("result");
  if (arr != nullptr && arr->IsArray() && arr->Size() > 0) {
    const game_develop_autopilot::util::JsonValue *value = (*arr)[0].Find("value");
    if (value != nullptr) {
      game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
      r["result"] = *value;
      return r;
    }
  }
  return monitors;
}

game_develop_autopilot::util::JsonValue handle_set_visuals(const game_develop_autopilot::util::JsonValue &args) {
  LogSystem::instance().log(LogLevel::Info, LogCategory::Tools,
                            "set_debug_visuals called");
  auto *ap = args.Find("action");
  if (!ap || !ap->IsString()) {
    return util::error_json("missing required parameter: action");
  }
  const std::string action = ap->GetString();
  if (action == "collision") {
    return handle_collision_debug(args);
  }
  if (action == "navigation") {
    return handle_navigation_debug(args);
  }
  if (action == "performance") {
    return handle_performance_debug(args);
  }
  game_develop_autopilot::util::JsonValue e(game_develop_autopilot::util::JsonValue::object_tag);
  e["error"] = game_develop_autopilot::util::JsonValue(
      "unknown action '" + action +
      "': expected collision, navigation or performance");
  return e;
}

} // namespace debug_ops
} // namespace game_develop_autopilot
