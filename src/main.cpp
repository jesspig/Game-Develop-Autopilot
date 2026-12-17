#include <cstdlib>
#include <exception>
#include <memory>
#include <new>
#include <string>
#include <typeinfo>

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
#include "core/storage/gda_home.hpp"
#include "core/observability/log_persist.hpp"
#include "core/observability/log_system.hpp"
#include "core/mode_detector.hpp"
#include "core/observability/monitor.hpp"
#include "core/observability/perf_sampler.hpp"
#include "core/observability/sanitize_policy.hpp"
#include "core/scene_dirty_tracker.hpp"
#include "core/server_context.hpp"
#include "runtime/game_bridge.hpp"
#include "tools/base/autopilot_tools.hpp"
#include "tools/domains/debugger/debugger_ops.hpp"
#include "tools/base/runtime_ops.hpp"
#include "tools/base/tool_runtime_adapter.hpp"
#include "ui/gda_log_dock.hpp"

static game_develop_autopilot::LogSystem &get_log_system() {
  return game_develop_autopilot::LogSystem::instance();
}

static void log_setup_failure(const char *step, const std::exception &e) {
  get_log_system().log(
      game_develop_autopilot::LogLevel::Error, game_develop_autopilot::LogCategory::System,
      std::string("plugin setup step failed (") + step + "): " +
          std::string(e.what()) + " (type=" + typeid(e).name() + ")");
}

static void log_setup_failure(const char *step) {
  get_log_system().log(game_develop_autopilot::LogLevel::Error,
                       game_develop_autopilot::LogCategory::System,
                       std::string("plugin setup step failed (") + step +
                           "): unknown exception");
}

static game_develop_autopilot::ServerContext *g_server_ctx = nullptr;
static std::shared_ptr<game_develop_autopilot::RegisteredToolRuntime> g_tool_runtime;

namespace game_develop_autopilot {

} // namespace game_develop_autopilot

static bool gda_cmdline_mode() {
  if (const char *force_headless_env = std::getenv("GDA_FORCE_HEADLESS")) {
    if (std::string(force_headless_env) == "1") return false;
  }
  auto *engine = godot::Engine::get_singleton();
  auto *ds = godot::DisplayServer::get_singleton();
  if (!engine || !engine->is_editor_hint() || !ds) return false;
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
  game_develop_autopilot::AutopilotTools *tools_singleton;
  godot::Ref<game_develop_autopilot::debugger_ops::OutputCaptureLogger>
      output_logger_;
  godot::Ref<game_develop_autopilot::debugger_ops::DebugCapturePlugin>
      debug_plugin_;
  godot::Ref<game_develop_autopilot::ExportGuard> export_guard_;
  static game_develop_autopilot::CommandQueue s_queue;

protected:
  static void _bind_methods() {}

public:
  GameDevelopAutopilotPlugin()
      : log_dock(nullptr), tools_singleton(nullptr) {}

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
  using game_develop_autopilot::LogCategory;
  using game_develop_autopilot::LogLevel;

  game_develop_autopilot::monitor::lifecycle("plugin_enter_tree");
  game_develop_autopilot::note_editor_startup();
  set_process_mode(godot::Node::PROCESS_MODE_ALWAYS);
  s_queue.open();
  game_develop_autopilot::perf_sampler::set_queue(&GameDevelopAutopilotPlugin::queue());
  game_develop_autopilot::sanitize_policy::initialize();
  game_develop_autopilot::LogPersist::instance().init_session();
  game_develop_autopilot::monitor::environment_snapshot();
  game_develop_autopilot::HomeResolver::set_data_dir_provider([]() {
    auto *os = godot::OS::get_singleton();
    if (!os) {
      return std::string();
    }
    return std::string(os->get_data_dir().utf8().get_data());
  });
  game_develop_autopilot::util::set_scheme_globalize_provider([](const std::string &p) {
    auto *settings = godot::ProjectSettings::get_singleton();
    if (!settings) {
      return std::string();
    }
    return std::string(settings->globalize_path(godot::String(p.c_str())).utf8().get_data());
  });
  try {
    auto *engine = godot::Engine::get_singleton();
    if (!engine) {
      get_log_system().log(LogLevel::Error, LogCategory::System,
                           "AutopilotTools singleton not registered: Engine "
                           "singleton unavailable");
    } else {
      if (engine->has_singleton("AutopilotTools")) {
        engine->unregister_singleton("AutopilotTools");
      }
      tools_singleton = memnew(game_develop_autopilot::AutopilotTools);
      engine->register_singleton("AutopilotTools", tools_singleton);
      get_log_system().log(LogLevel::Info, LogCategory::System,
                           "AutopilotTools singleton registered");
      game_develop_autopilot::monitor::lifecycle("tools_singleton_registered");
    }
  } catch (const std::exception &e) {
    log_setup_failure("autopilot tools singleton", e);
  } catch (...) {
    log_setup_failure("autopilot tools singleton");
  }
  get_log_system().log(LogLevel::Info, LogCategory::System,
                       "==== Game Develop Autopilot plugin starting (version " +
                           std::string(GDA_VERSION) + ") ====");
  game_develop_autopilot::runtime_ops::set_editor_queue(
      &GameDevelopAutopilotPlugin::queue());
  get_log_system().log(LogLevel::Info, LogCategory::System,
                       std::string("Runtime mode: ") +
                           (game_develop_autopilot::ModeDetector::is_editor()
                                ? "Editor"
                                : "Runtime"));

  if (gda_cmdline_mode()) {
    get_log_system().log(LogLevel::Info, LogCategory::System,
                         "cmdline mode: plugin UI/server disabled");
    return;
  }

  try {
    log_dock = memnew(game_develop_autopilot::GdaLogDock);
    log_dock->set_title("GDA Log");
    add_dock(log_dock);
    get_log_system().log(LogLevel::Debug, LogCategory::System,
                         "Bottom log dock registered");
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
        get_log_system().log(LogLevel::Info, LogCategory::System,
                             "Output capture logger registered");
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
      get_log_system().log(LogLevel::Info, LogCategory::System,
                           "Debugger capture plugin registered");
    }
  } catch (const std::exception &e) {
    log_setup_failure("debugger plugin", e);
  } catch (...) {
    log_setup_failure("debugger plugin");
  }

  g_tool_runtime = std::make_shared<game_develop_autopilot::RegisteredToolRuntime>();
  g_server_ctx = new (std::nothrow)
      game_develop_autopilot::ServerContext(GameDevelopAutopilotPlugin::queue());
  if (g_server_ctx) {
    g_server_ctx->set_tool_runtime(g_tool_runtime);
    bool started = g_server_ctx->start();
    if (started) {
      auto port = g_server_ctx->get_port();
      get_log_system().log(LogLevel::Info, LogCategory::Transport,
                            "Native control plane listening on " +
                                g_server_ctx->get_host() + ":" +
                                std::to_string(port));
      std::string ready = "{\"type\":\"server_ready\",\"host\":\"";
      ready += g_server_ctx->get_host();
      ready += "\",\"port\":";
      ready += std::to_string(port);
      ready += "}";
      game_develop_autopilot::LogPersist::instance().enqueue_trace(ready);
      game_develop_autopilot::monitor::lifecycle(
          "server_ready",
          game_develop_autopilot::monitor::build_attrs(
              {{"host", g_server_ctx->get_host()},
               {"port", std::to_string(port)}}));
    } else {
      get_log_system().log(LogLevel::Error, LogCategory::Transport,
                           "Native control plane start failed: " +
                               g_server_ctx->last_error());
      godot::UtilityFunctions::print(
          godot::String("[Game Develop Autopilot] Native control plane start failed: ") +
          godot::String::utf8(g_server_ctx->last_error().c_str()));
      game_develop_autopilot::monitor::error_event("server_start_failed", "server",
                                            g_server_ctx->last_error());
    }
  }

  export_guard_.instantiate();
  add_export_plugin(export_guard_);


  get_log_system().log(LogLevel::Info, LogCategory::System, "Plugin ready");
  game_develop_autopilot::monitor::lifecycle("plugin_ready");
}

void GameDevelopAutopilotPlugin::_process(double delta) {
  game_develop_autopilot::perf_sampler::tick(delta);
  game_develop_autopilot::LogPersist::instance().flush_on_main_thread();
  s_queue.drain(game_develop_autopilot::CommandQueue::kFrameDrainBudgetMs);
  game_develop_autopilot::ipc_transport::ipc_transport_instance().pump();
  if (log_dock) {
    log_dock->poll_new_entries();
  }
}

void GameDevelopAutopilotPlugin::_exit_tree() {
  try {
    s_queue.close();
    game_develop_autopilot::runtime_ops::set_editor_queue(nullptr);
    if (g_server_ctx) {
      g_server_ctx->stop();
      delete g_server_ctx;
      g_server_ctx = nullptr;
    }
    g_tool_runtime.reset();

    if (tools_singleton) {
      auto *engine = godot::Engine::get_singleton();
      if (engine && engine->has_singleton("AutopilotTools")) {
        engine->unregister_singleton("AutopilotTools");
      }
      memdelete(tools_singleton);
      tools_singleton = nullptr;
    }

    if (export_guard_.is_valid()) {
      remove_export_plugin(export_guard_);
      export_guard_.unref();
    }

    if (debug_plugin_.is_valid()) {
      remove_debugger_plugin(debug_plugin_);
      debug_plugin_.unref();
    }

    if (output_logger_.is_valid()) {
      auto *os = godot::OS::get_singleton();
      if (os) {
        os->remove_logger(output_logger_);
      }
      output_logger_.unref();
    }

    if (log_dock) {
      remove_dock(log_dock);
      memdelete(log_dock);
      log_dock = nullptr;
    }
    get_log_system().log(game_develop_autopilot::LogLevel::Info,
                         game_develop_autopilot::LogCategory::System,
                         "Editor plugin exited");
  } catch (const std::exception &e) {
    get_log_system().log(game_develop_autopilot::LogLevel::Error,
                         game_develop_autopilot::LogCategory::System,
                         "exit tree exception: " + std::string(e.what()) +
                             " (type=" + typeid(e).name() + ")");
  } catch (...) {
    get_log_system().log(game_develop_autopilot::LogLevel::Error,
                         game_develop_autopilot::LogCategory::System,
                         "exit tree exception: unknown exception");
  }
  game_develop_autopilot::LogPersist::instance().flush_on_main_thread();
  game_develop_autopilot::monitor::lifecycle("plugin_exit_tree");
}

extern "C" {
GDA_EXPORT GDExtensionBool
GDExtensionEntryPoint(GDExtensionInterfaceGetProcAddress p_get_proc_address,
                      GDExtensionClassLibraryPtr p_library,
                      GDExtensionInitialization *r_initialization) {
  godot::GDExtensionBinding::InitObject init(p_get_proc_address, p_library,
                                             r_initialization);

  init.register_initializer([](godot::ModuleInitializationLevel p_level) {
    try {
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
        if (!godot::Engine::get_singleton()->is_editor_hint()) {
          game_develop_autopilot::runtime::game_bridge::register_listener();
        }
        get_log_system().log(game_develop_autopilot::LogLevel::Info,
                             game_develop_autopilot::LogCategory::System,
                             "Scene level initialized");
        game_develop_autopilot::monitor::lifecycle("scene_level_initialized");
      }
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_EDITOR) {
        get_log_system().log(game_develop_autopilot::LogLevel::Info,
                             game_develop_autopilot::LogCategory::System,
                             "Editor level initialized");
        game_develop_autopilot::monitor::lifecycle("editor_level_initialized");

        game_develop_autopilot::debugger_ops::register_classes();

        godot::ClassDB::register_internal_class<game_develop_autopilot::GdaLogDock>();
        godot::ClassDB::register_internal_class<game_develop_autopilot::AutopilotTools>();
        godot::ClassDB::register_internal_class<game_develop_autopilot::ExportGuard>();
        godot::ClassDB::register_internal_class<GameDevelopAutopilotPlugin>();
        godot::EditorPlugins::add_by_type<GameDevelopAutopilotPlugin>();
      }
    } catch (const std::exception &e) {
      get_log_system().log(game_develop_autopilot::LogLevel::Error,
                           game_develop_autopilot::LogCategory::System,
                           "initializer exception: " + std::string(e.what()));
    } catch (...) {
      get_log_system().log(game_develop_autopilot::LogLevel::Error,
                           game_develop_autopilot::LogCategory::System,
                           "initializer unknown exception");
    }
  });

  init.register_terminator([](godot::ModuleInitializationLevel p_level) {
    try {
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_EDITOR) {
        get_log_system().log(game_develop_autopilot::LogLevel::Info,
                             game_develop_autopilot::LogCategory::System,
                             "Editor level terminated");
        game_develop_autopilot::monitor::lifecycle("editor_level_terminated");
      }
      if (p_level == godot::MODULE_INITIALIZATION_LEVEL_SCENE) {
        game_develop_autopilot::runtime::game_bridge::unregister_listener();
        get_log_system().log(game_develop_autopilot::LogLevel::Info,
                             game_develop_autopilot::LogCategory::System,
                             "Scene level terminated");
        game_develop_autopilot::monitor::lifecycle("scene_level_terminated");
      }
    } catch (const std::exception &e) {
      get_log_system().log(game_develop_autopilot::LogLevel::Error,
                           game_develop_autopilot::LogCategory::System,
                           "terminator exception: " + std::string(e.what()));
    } catch (...) {
      get_log_system().log(game_develop_autopilot::LogLevel::Error,
                           game_develop_autopilot::LogCategory::System,
                           "terminator unknown exception");
    }
  });

  return init.init();
}
}
