#include "plugin_config.hpp"

#include <exception>
#include <string>
#include <system_error>
#include <utility>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>

#include "util/json_value.hpp"

#include "core/path_util.hpp"
#include "core/storage/project_store.hpp"
#include "core/storage/storage_paths.hpp"
#include "core/observability/operation_log.hpp"
#include "util/project_path.hpp"

namespace game_develop_autopilot {

namespace {
constexpr const char *kPortKey = "port";
constexpr const char *kShowTimeKey = "show_time";
constexpr const char *kDesensitizeKey = "desensitize";
} // namespace

namespace {

std::string global_config_file_path() {
  const std::string project = util::current_project_root_path();
  if (!project.empty() && ProjectStore::install_state(project) == InstallScopeState::kProject) {
    return StoragePaths::project_config_path(project);
  }
  return StoragePaths::global_config_path();
}

std::string project_config_file_path() {
  return StoragePaths::project_config_path(util::current_project_root_path());
}

ConfigReadStatus read_config_object(const std::string &path,
                                    game_develop_autopilot::util::JsonValue::Object &doc,
                                    std::string &error) {
  error.clear();
  godot::Ref<godot::FileAccess> file =
      godot::FileAccess::open(godot::String::utf8(path.c_str()),
                              godot::FileAccess::READ);
  if (file.is_null()) {
    return ConfigReadStatus::kMissing;
  }
  godot::String content = file->get_as_text();
  file->close();
  try {
    game_develop_autopilot::util::JsonValue parsed = game_develop_autopilot::util::JsonValue::Parse(content.utf8().get_data());
    if (!parsed.IsObject()) {
      error = "config root is not a JSON object";
      return ConfigReadStatus::kParseFailed;
    }
    doc = std::move(parsed.GetObject());
    return ConfigReadStatus::kOk;
  } catch (const game_develop_autopilot::util::JsonError &e) {
    error = std::string(e.what());
  } catch (const std::exception &e) {
    error = e.what();
  } catch (...) {
    error = "unknown exception";
  }
  return ConfigReadStatus::kParseFailed;
}

util::JsonValue read_config_value(const std::string &path, const char *key) {
  util::JsonValue::Object doc;
  std::string error;
  if (read_config_object(path, doc, error) == ConfigReadStatus::kParseFailed) {
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::System, "Plugin config read failed",
        std::string("key=") + key + " path=" + path + " reason=" + error);
  }
  const auto it = doc.find(key);
  return it == doc.end() ? util::JsonValue() : std::move(it->second);
}

bool write_config_value(const std::string &path, const char *key,
                        const game_develop_autopilot::util::JsonValue &value) {
  if (path.empty()) {
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::System,
        "Plugin config write rejected: storage path unavailable",
        std::string("key=") + key);
    return false;
  }
  const std::string dir = parent_dir(path, 1);
  if (dir.empty() ||
      godot::DirAccess::make_dir_recursive_absolute(
          godot::String::utf8(dir.c_str())) != godot::OK) {
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::System,
        "Plugin config directory creation failed",
        std::string("path=") + path);
    return false;
  }
  game_develop_autopilot::util::JsonValue::Object doc;
  std::string error;
  const ConfigReadStatus status = read_config_object(path, doc, error);
  std::string content;
  if (!PluginConfig::merge_value(status, doc, key, value, content)) {
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::System,
        "Plugin config parse failed, refusing to overwrite",
        std::string("path=") + path + " reason=" + error);
    return false;
  }
  if (!write_file_atomically(path, content)) {
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::System, "Plugin config write failed",
        std::string("path=") + path + " reason=atomic write failed");
    return false;
  }
  return true;
}

} // namespace

int PluginConfig::load_port() {
  const std::string path = project_config_file_path();
  if (path.empty()) {
    OperationLog::instance().log(
        LogSeverity::Error, OperationCategory::System,
        "Plugin config path unavailable for port lookup");
    return -1;
  }
  auto value = read_config_value(path, kPortKey);
  return value.IsInt() ? static_cast<int>(value.GetInt()) : -1;
}

bool PluginConfig::save_port(int port) {
  return write_config_value(project_config_file_path(), kPortKey,
                             game_develop_autopilot::util::JsonValue(static_cast<int64_t>(port)));
}

bool PluginConfig::load_show_time() {
  const std::string path = global_config_file_path();
  if (path.empty()) {
    OperationLog::instance().log(
        LogSeverity::Error, OperationCategory::System,
        "Plugin config path unavailable for show_time lookup");
    return true;
  }
  auto value = read_config_value(path, kShowTimeKey);
  return !value.IsBool() || value.GetBool();
}

bool PluginConfig::save_show_time(bool show) {
  return write_config_value(global_config_file_path(), kShowTimeKey,
                             game_develop_autopilot::util::JsonValue(show));
}

bool PluginConfig::load_desensitize() {
  const std::string path = global_config_file_path();
  if (path.empty()) {
    OperationLog::instance().log(
        LogSeverity::Error, OperationCategory::System,
        "Plugin config path unavailable for desensitize lookup");
    return true;
  }
  auto value = read_config_value(path, kDesensitizeKey);
  return !value.IsBool() || value.GetBool();
}

bool PluginConfig::save_desensitize(bool value) {
  return write_config_value(global_config_file_path(), kDesensitizeKey,
                            game_develop_autopilot::util::JsonValue(value));
}

} // namespace game_develop_autopilot
