#include <cstdlib>
#include <exception>
#include <initializer_list>
#include <memory>
#include <string>
#include <typeinfo>
#include <utility>

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_plugin.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <version.hpp>

#include "core/command_queue.hpp"
#include "util/project_path.hpp"
#include "core/transport/ipc_transport.hpp"
#include "core/editor_readiness.hpp"
#include "core/export_guard.hpp"
#include "core/observability/debugger_run_log.hpp"
#include "core/observability/editor_output_log.hpp"
#include "core/observability/operation_log.hpp"
#include "core/observability/sanitize_policy.hpp"
#include "core/mode_detector.hpp"
#include "core/scene_dirty_tracker.hpp"
#include "core/server_context.hpp"
#include "runtime/game_bridge.hpp"
#include "runtime/runtime_ops.hpp"
#include "composition/engine.hpp"
#include "composition/godot_action_catalog.hpp"
#include "runtime/debugger_ops.hpp"
#include "ui/gda_log_dock.hpp"
#include "plugin_teardown.hpp"

using game_develop_autopilot::OperationCategory;
using game_develop_autopilot::OperationEvent;
using game_develop_autopilot::LogSeverity;
using game_develop_autopilot::OperationLog;
using Json = game_develop_autopilot::util::JsonValue;

static void log_setup_failure(const char *step, const std::exception &e) {
  Json data(Json::object_tag);
  data["step"] = step;
  data["exception"] = e.what();
  data["exception_type"] = typeid(e).name();
  OperationLog::instance().log_typed(
      LogSeverity::Error, OperationCategory::System, "setup.failed", "plugin",
      std::string("plugin setup step failed (") + step + ")", std::move(data));
}

static void log_setup_failure(const char *step) {
  Json data(Json::object_tag);
  data["step"] = step;
  OperationLog::instance().log_typed(
      LogSeverity::Error, OperationCategory::System, "setup.failed", "plugin",
      std::string("plugin setup step failed (") + step +
          "): unknown exception",
      std::move(data));
}

static std::unique_ptr<game_develop_autopilot::ServerContext> g_server_ctx;

static bool gda_cmdline_mode() {
  if (const char *force_headless_env = std::getenv("GDA_FORCE_HEADLESS")) {
    if (std::string(force_headless_env) == "1")
      return false;
  }
  auto *engine = godot::Engine::get_singleton();
  auto *ds = godot::DisplayServer::get_singleton();
  if (!engine || !engine->is_editor_hint() || !ds)
    return false;
  return !ds->window_can_draw();
}

#ifdef _WIN32
#define GDA_EXPORT __declspec(dllexport)
#else
#define GDA_EXPORT
#endif

class GameDevelopAutopilotPlugin : public godot::EditorPlugin {
  GDCLASS(GameDevelopAutopilotPlugin, godot::EditorPlugin)

  game_develop_autopilot::GdaLogDock *log_dock;
  godot::Ref<game_develop_autopilot::debugger_ops::OutputCaptureLogger>
      output_logger_;
  godot::Ref<game_develop_autopilot::debugger_ops::DebugCapturePlugin>
      debug_plugin_;
  godot::Ref<game_develop_autopilot::ExportGuard> export_guard_;
  static game_develop_autopilot::CommandQueue s_queue;

protected:
  static void _bind_methods() {}

public:
  GameDevelopAutopilotPlugin() : log_dock(nullptr) {}

  void _enter_tree() override;
  void _exit_tree() override;
  void _process(double delta) override;
  godot::String
  _get_unsaved_status(const godot::String &p_for_scene) const override;

  static game_develop_autopilot::CommandQueue &queue() { return s_queue; }
};

game_develop_autopilot::CommandQueue GameDevelopAutopilotPlugin::s_queue;

godot::String GameDevelopAutopilotPlugin::_get_unsaved_status(
    const godot::String &p_for_scene) const {
  if (game_develop_autopilot::scene_dirty_tracker::is_current_scene_dirty()) {
    return p_for_scene;
  }
  return godot::String();
}

void GameDevelopAutopilotPlugin::_enter_tree() {
  game_develop_autopilot::sanitize_policy::initialize();
  game_develop_autopilot::util::set_scheme_globalize_provider(
      [](const std::string &p) {
        auto *settings = godot::ProjectSettings::get_singleton();
        if (!settings) {
          return std::string();
        }
        return std::string(
            settings->globalize_path(godot::String(p.c_str())).utf8().get_data());
      });
  const std::string project_root =
      game_develop_autopilot::util::current_project_root_path();
  OperationLog &journal = OperationLog::instance();
  journal.initialize(project_root);
  game_develop_autopilot::EditorOutputLog::instance().initialize(project_root);
  game_develop_autopilot::DebuggerSessionIndex::instance().initialize(project_root);
  Json start(Json::object_tag);
  start["version"] = GDA_VERSION;
  start["runtime_mode"] =
      game_develop_autopilot::ModeDetector::is_editor() ? "Editor" : "Runtime";
  journal.log_typed(LogSeverity::Info, OperationCategory::System,
                    "plugin.enter_tree", "plugin",
                    "Game Develop Autopilot plugin starting", std::move(start));
  game_develop_autopilot::note_editor_startup();
  set_process_mode(godot::Node::PROCESS_MODE_ALWAYS);
  s_queue.open();
  game_develop_autopilot::runtime_ops::set_editor_queue(&s_queue);

  export_guard_.instantiate();
  add_export_plugin(export_guard_);

  if (gda_cmdline_mode()) {
    Json data(Json::object_tag);
    data["reason"] = "no drawable window";
    journal.log_typed(LogSeverity::Info, OperationCategory::System,
                      "plugin.cmdline_mode", "plugin",
                      "cmdline mode: plugin UI disabled", std::move(data));
    return;
  }

  try {
    log_dock = memnew(game_develop_autopilot::GdaLogDock);
    log_dock->set_title("GDA Log");
    add_dock(log_dock);
    journal.log_typed(LogSeverity::Debug, OperationCategory::System,
                      "plugin.log_dock", "plugin", "Bottom log dock registered",
                      Json(Json::object_tag));
  } catch (const std::exception &e) {
    log_setup_failure("log dock", e);
  } catch (...) {
    log_setup_failure("log dock");
  }

  try {
    output_logger_ = game_develop_autopilot::debugger_ops::create_output_logger();
    if (output_logger_.is_valid()) {
      auto *os = godot::OS::get_singleton();
      if (os) {
        os->add_logger(output_logger_);
        journal.log_typed(LogSeverity::Info, OperationCategory::System,
                          "plugin.output_logger", "plugin",
                          "Output capture logger registered",
                          Json(Json::object_tag));
      }
    }
  } catch (const std::exception &e) {
    log_setup_failure("output logger", e);
  } catch (...) {
    log_setup_failure("output logger");
  }

  try {
    debug_plugin_ = game_develop_autopilot::debugger_ops::create_debug_plugin();
    if (debug_plugin_.is_valid()) {
      add_debugger_plugin(debug_plugin_);
      journal.log_typed(LogSeverity::Info, OperationCategory::System,
                        "plugin.debugger_capture", "plugin",
                        "Debugger capture plugin registered",
                        Json(Json::object_tag));
    }
  } catch (const std::exception &e) {
    log_setup_failure("debugger plugin", e);
  } catch (...) {
    log_setup_failure("debugger plugin");
  }

  try {
    g_server_ctx = std::make_unique<game_develop_autopilot::ServerContext>
                   (GameDevelopAutopilotPlugin::queue());
  } catch (const std::exception &e) {
    log_setup_failure("server context", e);
  } catch (...) {
    log_setup_failure("server context");
  }
  if (g_server_ctx) {
    g_server_ctx->set_executor(game_develop_autopilot::composition::execute);
    bool started = g_server_ctx->start();
    if (started) {
      g_server_ctx->configure_action_catalog(
          game_develop_autopilot::composition::godot_action_catalog("godot-editor").Dump(),
          [](const game_develop_autopilot::util::JsonValue &step, bool exporting,
             std::string &gate_error) {
            static const game_develop_autopilot::composition::actions::Catalog catalog = []() {
              game_develop_autopilot::composition::actions::Catalog parsed;
              std::string parse_error;
              game_develop_autopilot::composition::actions::parse_catalog(
                  game_develop_autopilot::composition::godot_action_catalog("godot-editor"),
                  parsed, parse_error);
              return parsed;
            }();
            game_develop_autopilot::composition::actions::Binding binding;
            return game_develop_autopilot::composition::actions::backend_gate_code(
                catalog, catalog.backend, step, binding, gate_error, exporting);
          });
      auto port = g_server_ctx->get_port();
      Json listening(Json::object_tag);
      listening["host"] = g_server_ctx->get_host();
      listening["port"] = port;
      journal.log_typed(
          LogSeverity::Info, OperationCategory::Transport,
          "control_plane.listening", "transport",
          "IPC control plane listening on " + g_server_ctx->get_host() + ":" +
              std::to_string(port),
          std::move(listening));
    } else {
      Json failure(Json::object_tag);
      failure["error"] = g_server_ctx->last_error();
      journal.log_typed(LogSeverity::Error, OperationCategory::Transport,
                        "control_plane.start_failed", "transport",
                        "IPC control plane start failed", std::move(failure));
      godot::UtilityFunctions::print(
          godot::String("[Game Develop Autopilot] IPC control plane start failed: ") +
          godot::String::utf8(g_server_ctx->last_error().c_str()));
    }
  }

  journal.log_typed(LogSeverity::Info, OperationCategory::System,
                    "plugin.ready", "plugin", "Plugin ready",
                    Json(Json::object_tag));
}

void GameDevelopAutopilotPlugin::_process(double delta) {
  (void)delta;
  s_queue.drain(game_develop_autopilot::CommandQueue::kFrameDrainBudgetMs);
  game_develop_autopilot::runtime_ops::process_pending();
  if (g_server_ctx) {
    g_server_ctx->pump();
  } else {
    game_develop_autopilot::ipc_transport::ipc_transport_instance().pump();
  }
  if (log_dock) {
    log_dock->poll_new_entries();
  }
}

void GameDevelopAutopilotPlugin::_exit_tree() {
  OperationLog &journal = OperationLog::instance();
  auto report = [&](const std::string &step, const std::string &error) {
    Json data(Json::object_tag);
    data["exception"] = error;
    data["exception_type"] = step;
    journal.log_typed(LogSeverity::Error, OperationCategory::System,
                      "plugin.exit_exception", "plugin",
                      "exit tree exception", std::move(data));
  };
  game_develop_autopilot::TeardownSteps steps(report);
  steps.run_all({
      {"queue", [&]() { s_queue.close(); }},
      {"runtime_queue", [&]() {
        game_develop_autopilot::runtime_ops::set_editor_queue(nullptr);
      }},
      {"server_context", [&]() {
        if (g_server_ctx) {
          g_server_ctx->stop();
          g_server_ctx.reset();
        }
      }},
      {"export_guard", [&]() {
        if (export_guard_.is_valid()) {
          remove_export_plugin(export_guard_);
          export_guard_.unref();
        }
      }},
      {"debug_plugin", [&]() {
        if (debug_plugin_.is_valid()) {
          remove_debugger_plugin(debug_plugin_);
          debug_plugin_.unref();
        }
      }},
      {"output_logger", [&]() {
        if (output_logger_.is_valid()) {
          auto *os = godot::OS::get_singleton();
          if (os) os->remove_logger(output_logger_);
          output_logger_.unref();
        }
      }},
      {"dock_remove", [&]() {
        if (log_dock) remove_dock(log_dock);
      }},
      {"dock_delete", [&]() {
        if (log_dock) {
          memdelete(log_dock);
          log_dock = nullptr;
        }
      }},
  });
  journal.log_typed(LogSeverity::Info, OperationCategory::System,
                    "plugin.exit_tree", "plugin", "Editor plugin exited",
                    Json(Json::object_tag));
  journal.shutdown();
  game_develop_autopilot::EditorOutputLog::instance().shutdown();
}

extern "C" {
GDA_EXPORT GDExtensionBool GDExtensionEntryPoint(
    GDExtensionInterfaceGetProcAddress p_get_proc_address,
    GDExtensionClassLibraryPtr p_library,
    GDExtensionInitialization *r_initialization) {
  godot::GDExtensionBinding::InitObject init(p_get_proc_address, p_library,
                                             r_initialization);

  init.register_initializer([](godot::ModuleInitializationLevel p_level) {
    try {
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
        if (!godot::Engine::get_singleton()->is_editor_hint()) {
          const std::string project_root =
              game_develop_autopilot::util::current_project_root_path();
          game_develop_autopilot::DebuggerRunLog::instance().initialize(project_root);
          game_develop_autopilot::DebuggerRunLog::instance().log_event(
              "info", "run.scene.initialized", "Scene level initialized",
              Json(Json::object_tag));
          game_develop_autopilot::runtime::game_bridge::register_listener();
        }
      }
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_EDITOR) {
        game_develop_autopilot::debugger_ops::register_classes();

        godot::ClassDB::register_internal_class<
            game_develop_autopilot::GdaLogDock>();
        godot::ClassDB::register_internal_class<
            game_develop_autopilot::ExportGuard>();
        godot::ClassDB::register_internal_class<GameDevelopAutopilotPlugin>();
        godot::EditorPlugins::add_by_type<GameDevelopAutopilotPlugin>();
      }
    } catch (const std::exception &e) {
      Json data(Json::object_tag);
      data["exception"] = e.what();
      data["phase"] = "initializer";
      OperationLog::instance().log_typed(
          LogSeverity::Error, OperationCategory::System, "plugin.initializer",
          "plugin", "initializer exception", std::move(data));
    } catch (...) {
      OperationLog::instance().log_typed(
          LogSeverity::Error, OperationCategory::System, "plugin.initializer",
          "plugin", "initializer unknown exception",
          Json(Json::object_tag));
    }
  });

  init.register_terminator([](godot::ModuleInitializationLevel p_level) {
    try {
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_EDITOR &&
          OperationLog::instance().active()) {
        OperationLog::instance().log_typed(
            LogSeverity::Info, OperationCategory::System,
            "editor.terminated", "plugin", "Editor level terminated",
            Json(Json::object_tag));
        OperationLog::instance().shutdown();
      }
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
        game_develop_autopilot::runtime::game_bridge::unregister_listener();
        if (game_develop_autopilot::DebuggerRunLog::instance().active()) {
          game_develop_autopilot::DebuggerRunLog::instance().log_event(
              "info", "run.scene.terminated", "Scene level terminated",
              Json(Json::object_tag));
          game_develop_autopilot::DebuggerRunLog::instance().shutdown();
        }
      }
    } catch (const std::exception &e) {
      Json data(Json::object_tag);
      data["exception"] = e.what();
      data["phase"] = "terminator";
      OperationLog::instance().log_typed(
          LogSeverity::Error, OperationCategory::System,
          "plugin.terminator", "plugin", "terminator exception",
          std::move(data));
    } catch (...) {
      OperationLog::instance().log_typed(
          LogSeverity::Error, OperationCategory::System, "plugin.terminator",
          "plugin", "terminator unknown exception",
          Json(Json::object_tag));
    }
  });

  return init.init();
}
}
