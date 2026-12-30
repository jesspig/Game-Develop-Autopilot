#include "app/commands/driver.hpp"

#include "app/output.hpp"
#include "backends/backend.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/lock.hpp"
#include "platform/platform.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

std::string config_path(const std::string& cli_home) {
  return platform::path_join(cli_home, "config.json");
}

}  // namespace

std::string default_backend(const std::string& cli_home) {
  std::string text;
  std::string error;
  if (!platform::fs_read_file(config_path(cli_home), text, error)) return std::string(backends::kDefaultBackend);
  model::JsonValue document;
  if (!model::parse_json(text, document, error) || !document.is_object()) return std::string(backends::kDefaultBackend);
  const model::JsonValue* value = document.find("default_backend");
  if (value == nullptr || !value->is_string()) return std::string(backends::kDefaultBackend);
  if (backends::find_backend(value->as_string()) == nullptr) return std::string(backends::kDefaultBackend);
  return value->as_string();
}

bool write_default_backend(const std::string& cli_home, const std::string& backend, std::string& error) {
  const std::string path = config_path(cli_home);
  const platform::LockAttempt lock = platform::lock_acquire(path + ".lock", 2000, 10000);
  if (lock.outcome != platform::LockOutcome::Acquired) {
    error = "cannot acquire config lock: " + path + ".lock";
    if (!lock.error.empty()) error += " (" + lock.error + ")";
    return false;
  }
  model::JsonValue document = model::JsonValue::object();
  std::string text;
  std::string read_error;
  if (platform::fs_read_file(path, text, read_error)) {
    model::JsonValue parsed = model::JsonValue::object();
    if (model::parse_json(text, parsed, read_error) && parsed.is_object()) document = std::move(parsed);
  }
  document.set("schema_version", model::JsonValue::number(1.0));
  document.set("default_backend", model::JsonValue::string(backend));
  if (!platform::fs_write_file(path, document.dump_pretty(), error)) {
    platform::lock_release(path + ".lock");
    return false;
  }
  platform::lock_release(path + ".lock");
  return true;
}

int driver_command(const CommandContext& context, const std::string& subcommand,
                    const std::vector<std::string>& positional) {
  if (subcommand == "list") {
    model::JsonValue out = model::JsonValue::object();
    model::JsonValue names = model::JsonValue::array();
    for (std::size_t i = 0; i < backends::kBackendCount; ++i) names.push(model::JsonValue::string(backends::kBackendNames[i]));
    out.set("backends", names);
    write_payload(context, out, "driver.list", true);
    return 0;
  }
  if (subcommand == "describe") {
    std::string name = positional.empty() ? default_backend(context.cli_home) : positional[0];
    const backends::BackendSpec* backend = backends::find_backend(name);
    if (backend == nullptr) return report_failure(context, "driver.describe", "unknown backend: " + name, "run gda driver list", 3, false, true);
    write_payload(context, backends::describe_json(*backend), "driver.describe", true);
    return 0;
  }
  if (subcommand == "status") {
    model::JsonValue out = model::JsonValue::object();
    out.set("default_backend", model::JsonValue::string(default_backend(context.cli_home)));
    write_payload(context, out, "driver.status", true);
    return 0;
  }
  if (subcommand == "use") {
    if (positional.empty()) return report_failure(context, "driver.use", "use requires a backend name", "run gda driver list", 3, false, true);
    const std::string name = positional[0];
    if (backends::find_backend(name) == nullptr) return report_failure(context, "driver.use", "unknown backend: " + name, "run gda driver list", 3, false, true);
    std::string error;
    if (!write_default_backend(context.cli_home, name, error)) return report_failure(context, "driver.use", error, std::string(), 2, false, true);
    model::JsonValue out = model::JsonValue::object();
    out.set("default_backend", model::JsonValue::string(name));
    write_payload(context, out, "driver.use", true);
    return 0;
  }
  return report_failure(context, "driver." + subcommand, "unknown driver subcommand: " + subcommand, "expected list, describe, status or use", 3, false, true);
}

}  // namespace app
}  // namespace cli
}  // namespace gda
