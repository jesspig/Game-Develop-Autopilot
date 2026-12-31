#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <version.hpp>

#include "app/commands/composed_exec.hpp"
#include "app/commands/context.hpp"
#include "app/composed_manifest.hpp"
#include "app/commands/driver.hpp"
#include "app/commands/log_stream.hpp"
#include "app/commands/log_tail.hpp"
#include "app/commands/helpers.hpp"
#include "app/commands/universal_discovery.hpp"
#include "services/gcp/request.hpp"
#include "services/target/probe.hpp"
#include "app/output.hpp"
#include "app/test_command.hpp"
#include "backends/backend.hpp"
#include "model/envelope.hpp"
#include "model/json_parse.hpp"
#include "model/exit_codes.hpp"
#include "model/version_output.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "platform/stdio.hpp"
#include "services/journal/cli_operation_log.hpp"
#include "services/target/installation.hpp"
#include "services/target/plugin_index.hpp"
#include "services/update/apply.hpp"
#include "spec/composed_tokens.hpp"
#include "spec/global_flags.hpp"
#include "spec/parse_global_options_ext.hpp"
#include "spec/parse_options.hpp"

namespace {

using gda::cli::model::EnvelopeMeta;

std::string current_directory() {
  std::string cwd;
  std::string error;
  if (!gda::cli::platform::fs_current_directory(cwd, error)) return std::string(".");
  return cwd;
}


std::string cli_home_path(const std::string& plugin_root) {
  return gda::cli::services::target::cli_home_for_plugin_root(plugin_root);
}

std::vector<std::string> split_fields(const std::string& text) {
  std::vector<std::string> fields;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t comma = text.find(',', start);
    const std::size_t length = comma == std::string::npos ? std::string::npos : comma - start;
    std::string part = text.substr(start, length);
    const std::size_t begin = part.find_first_not_of(" \t\r\n");
    if (begin != std::string::npos) {
      const std::size_t end = part.find_last_not_of(" \t\r\n");
      part = part.substr(begin, end - begin + 1);
      if (!part.empty()) fields.push_back(part);
    }
    if (comma == std::string::npos) break;
    start = comma + 1;
  }
  return fields;
}

gda::cli::app::CommandContext make_context(const std::string& cli_home,
                                             const gda::cli::spec::OptionsView& options) {
  gda::cli::app::CommandContext context;
  context.options = &options;
  context.cwd = current_directory();
  context.plugin_root = gda::cli::services::target::plugin_index_root();
  context.cli_home = cli_home;
  context.pretty = options.boolean("--pretty");
  std::string fields_text;
  if (options.text("--fields", fields_text)) context.fields = split_fields(fields_text);
  return context;
}

int usage_error(const std::string& message, const std::string& suggestion) {
  const gda::cli::model::JsonValue envelope = gda::cli::model::failure_envelope(
      "", gda::cli::model::ExitCode::kUsage, message, false, suggestion, nullptr, EnvelopeMeta());
  std::string text = gda::cli::model::render_json(envelope, false);
  text.push_back('\n');
  gda::cli::platform::write_stdout(text);
  gda::cli::platform::write_stderr("[gda] " + message + "\n");
  return gda::cli::model::exit_value(gda::cli::model::ExitCode::kUsage);
}

using namespace gda::cli;
namespace target = gda::cli::services::target;
namespace universal = gda::cli::app::universal;

int finish_program(const app::CommandContext& context, app::Program program, bool dry_run) {
  if (!dry_run) return app::execute_composed(context, std::move(program));
  if (!program.count) return app::report_failure(context, program.command, "empty program", {}, 3, false, true);
  model::JsonValue data = model::JsonValue::object();
  data.set("dry_run", model::JsonValue::boolean(true));
  data.set("steps", model::JsonValue::number(static_cast<double>(program.count)));
  model::JsonValue plan = model::JsonValue::array();
  for (const auto& item : program.preview) plan.push(item);
  data.set("plan", std::move(plan));
  app::write_payload(context, std::move(data), program.command, true);
  return 0;
}

int append_step(const app::CommandContext& context, app::Program& program,
                std::vector<std::string> args, const std::string& backend) {
  const bool batch = program.command == "batch";
  const auto fail = [&](const std::string& message, const std::string& suggestion = "run gda --help") {
    const auto prefix = batch ? "step " + std::to_string(program.count + 1) + ": " : "";
    return app::report_failure(context, program.command, prefix + message, suggestion, 3, false, true);
  };
  std::vector<bool> skip(args.size(), false);
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto name = args[i].substr(0, args[i].find('='));
    spec::FlagType type;
    if (batch && spec::global_flag_type(name, type)) return fail(name + " belongs outside batch steps");
    if (name != "--args-file") continue;
    std::string path;
    if (args[i] == name) {
      if (i + 1 >= args.size() || args[i + 1].rfind("--", 0) == 0) return fail("missing --args-file path");
      path = args[i + 1];
      skip[i + 1] = true;
    } else {
      path = args[i].substr(name.size() + 1);
    }
    std::string content;
    std::string error;
    if (path == "-") {
      if (batch) return fail("--args-file - cannot read standard input inside batch steps", "pass --args-file outside batch steps");
      if (!platform::read_stdin_all(content, error)) return fail("cannot read --args-file from standard input");
    } else if (path.empty() || !platform::fs_read_file(path, content, error)) {
      return fail("cannot read --args-file");
    }
    if (content.compare(0, 3, "\xEF\xBB\xBF") == 0) content.erase(0, 3);
    if (content.find('\0') != std::string::npos) return fail("invalid --args-file content");
    args[i] = "--args=" + content;
  }
  std::vector<std::string> expanded;
  expanded.reserve(args.size());
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (!skip[i]) expanded.push_back(args[i]);
  }
  auto parsed = spec::parse_composed(expanded);
  if (!parsed.ok) return fail(parsed.error, parsed.suggestion);
  parsed.plan.backend = backend;
  return program.append(context, parsed.plan);
}

int run_batch(const app::CommandContext& context, const std::string& backend, bool dry_run) {
  app::Program program;
  program.command = "batch";
  std::string line;
  while (std::getline(std::cin, line)) {
    if (program.count == 0 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
    model::JsonValue row;
    std::string error;
    std::vector<std::string> args;
    if (line.find('\0') == std::string::npos && model::parse_json(line, row, error) && row.is_array()) {
      for (const auto& item : row.items()) {
        if (!item.is_string() || item.as_string().find('\0') != std::string::npos) {
          args.clear();
          break;
        }
        args.push_back(item.as_string());
      }
    }
    if (args.empty()) {
      return app::report_failure(context, "batch", "expected a non-empty JSON argv array on line " +
                                 std::to_string(program.count + 1), {}, 3, false, true);
    }
    const int code = append_step(context, program, std::move(args), backend);
    if (code != 0) return code;
  }
  if (!std::cin.eof() || std::cin.bad()) {
    return app::report_failure(context, "batch", "cannot read batch input", {}, 3, false, true);
  }
  return finish_program(context, std::move(program), dry_run);
}

int write_universal_diagnostic(const app::CommandContext& context, const std::string& diagnostic,
                               int exit_code) {
  model::JsonValue payload;
  std::string error;
  if (!model::parse_json(target::redact_value(diagnostic), payload, error) || !payload.is_object()) {
    return usage_error("invalid discovery diagnostic", "run gda discover --help");
  }
  const std::string message = target::string_field(payload, "message");
  const std::string suggestion = target::string_field(payload, "suggestion");
  const std::string field_path = target::string_field(payload, "field_path");
  const model::JsonValue* code = payload.find("error_code");
  const model::JsonValue* step = payload.find("step");
  model::JsonValue details = model::JsonValue::object();
  details.set("error_code", code != nullptr ? *code : model::JsonValue::number(0));
  details.set("step", step != nullptr ? *step : model::JsonValue::number(0));
  details.set("field_path", model::JsonValue::string(field_path));
  return app::report_failure(context, "discover", message, suggestion, exit_code, false, true, &details);
}

int discover_command(const app::CommandContext& context, const std::vector<std::string>& args) {
  using namespace gda::cli;
  using universal::ExitState;
  bool json_format = false;
  bool instances_only = false;
  bool prune_stale = false;
  std::string backend;
  std::string instance;
  std::string action;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::size_t eq = args[i].find('=');
    const std::string key = eq == std::string::npos ? args[i] : args[i].substr(0, eq);
    std::string value = eq == std::string::npos ? std::string() : args[i].substr(eq + 1);
    if (key == "--format" || key == "--backend" || key == "--instance" || key == "--action") {
      if (value.empty()) {
        if (i + 1 >= args.size()) return usage_error("missing value for " + key, "run gda discover --help");
        value = args[++i];
      }
      if (key == "--format") {
        if (value != "json") return usage_error("unsupported format: " + value, "use --format json");
        json_format = true;
      } else if (key == "--backend") backend = value;
      else if (key == "--instance") instance = value;
      else action = value;
    } else if (key == "--instances") {
      instances_only = true;
    } else if (key == "--prune-stale") {
      prune_stale = true;
    } else {
      return usage_error("unknown discover option: " + key, "run gda discover --help");
    }
  }
  const std::string registry_path = platform::path_join(
      platform::path_join(context.cwd, ".gda"), "instances");
  const std::string logs_dir = platform::path_join(platform::path_join(context.cwd, ".gda"), "logs");
  std::string error;
  if (instances_only || prune_stale) {
    std::vector<target::InstanceRegistration> records;
    if (!target::load_registrations(registry_path, records, error)) {
      return usage_error(error, "check the .gda/instances file");
    }
    if (prune_stale) {
      std::size_t removed = 0;
      if (!target::prune_stale_registrations(
              registry_path,
              [](const target::InstanceRegistration& record) {
                return !record.stale && target::cached_endpoint_alive(record.port) == true;
              },
              removed, error)) {
        return usage_error(error, "check the .gda/instances file");
      }
      model::JsonValue result = model::JsonValue::object();
      result.set("pruned", model::JsonValue::number(static_cast<double>(removed)));
      app::write_payload(context, std::move(result), "discover", true);
      return 0;
    }
    auto list = model::JsonValue::object();
    auto items = model::JsonValue::array();
    for (const target::InstanceRegistration& record : records) {
      auto item = model::JsonValue::object();
      item.set("instance_id", model::JsonValue::string(record.instance_id));
      item.set("backend", model::JsonValue::string(record.backend));
      item.set("host", model::JsonValue::string(record.host));
      item.set("port", model::JsonValue::number(static_cast<double>(record.port)));
      item.set("project", model::JsonValue::string(target::redact_value(record.project)));
      item.set("updated_at", model::JsonValue::string(record.updated_at));
      item.set("stale", model::JsonValue::boolean(record.stale));
      items.push(std::move(item));
    }
    list.set("instances", std::move(items));
    app::write_payload(context, std::move(list), "discover", true);
    return 0;
  }
  if (!json_format && action.empty() && backend.empty() && instance.empty()) {
    app::write_payload(context, universal::render_top_help(), "discover", true);
    return 0;
  }
  std::vector<target::InstanceRegistration> registrations;
  if (!target::load_registrations(registry_path, registrations, error)) {
    return usage_error(error, "check the .gda/instances file");
  }
  std::vector<target::PluginInstanceRecord> plugin_records;
  read_plugin_instance_index(context.plugin_root, plugin_records);
  if (registrations.empty()) {
    for (const target::PluginInstanceRecord& record : plugin_records) {
      target::InstanceRegistration converted;
      converted.instance_id = record.instance_id;
      converted.backend = "godot";
      converted.host = "127.0.0.1";
      converted.port = record.native_port();
      converted.project = target::redact_value(record.project_path);
      converted.updated_at = platform::clock_format_iso_millis(record.started_at > 0 ? record.started_at : platform::clock_now_millis());
      if (target::valid_registration(converted)) registrations.push_back(std::move(converted));
    }
  }
  const universal::SelectionResult selection = universal::select_instance(registrations, instance, backend);
  if (selection.kind != universal::SelectionKind::kOk) {
    return write_universal_diagnostic(context, universal::format_diagnostic(selection.failure),
                                      selection.failure.exit_code);
  }
  const target::InstanceRegistration& chosen = selection.matched.front();
  if (!backend.empty() && chosen.backend != backend) {
    return write_universal_diagnostic(context,
        universal::failure_diagnostic(24, static_cast<int>(ExitState::kTransportFailure),
                                      "selected instance backend mismatch", "run discovery again", "backend", 1),
        static_cast<int>(ExitState::kTransportFailure));
  }
  services::session::Endpoint endpoint;
  endpoint.kind = services::session::EndpointKind::kTcp;
  endpoint.host = chosen.host;
  endpoint.port = static_cast<std::uint16_t>(chosen.port);
  for (const target::PluginInstanceRecord& record : plugin_records) {
    if (record.instance_id != chosen.instance_id || !record.ipc.present) continue;
    endpoint = record.ipc.endpoint;
    break;
  }
  const app::NativeCall call = app::native_call(
      endpoint, "capabilities.get",
      {services::gcp::RequestParam{"protocol_version", "1"},
       services::gcp::RequestParam{"surface", "actions"}},
      chosen.instance_id, app::request_timeout_millis(*context.options));
  const std::string traceparent = services::gcp::make_traceparent();
  const std::string segment = target::log_segment_name(chosen.instance_id, chosen.updated_at);
  const std::string log_message = "capabilities.get instance=" + chosen.instance_id +
                                  " backend=" + chosen.backend +
                                  " traceparent=" + traceparent;
  target::append_log_segment(logs_dir, segment,
      target::format_log_line(platform::clock_format_iso_millis(platform::clock_now_millis()),
                              chosen.instance_id, chosen.backend, "info", log_message, traceparent), error);
  if (!call.ok) {
    if (call.exit_code == 8) target::mark_instance_stale(registry_path, chosen.instance_id, error);
    const int code = call.exit_code > 0 ? call.exit_code : static_cast<int>(ExitState::kTransportFailure);
    return write_universal_diagnostic(context,
        universal::failure_diagnostic(8, code, call.message, call.suggestion, "capabilities.get", 2), code);
  }
  universal::DiscoveryFailure generation_failure;
  if (!universal::validate_catalog_generation(call.result, chosen.instance_id, generation_failure)) {
    return write_universal_diagnostic(context, universal::format_diagnostic(generation_failure),
                                      generation_failure.exit_code);
  }
  if (!action.empty()) {
    model::JsonValue help;
    std::string help_error;
    if (!universal::render_action_help(call.result, action, help, help_error)) {
      return usage_error(help_error, "run gda discover --format json");
    }
    app::write_payload(context, std::move(help), "discover", true);
    return 0;
  }
  app::write_payload(context, universal::render_commands_json(call.result, GDA_VERSION), "discover", true);
  return 0;
}
int show_help(const std::vector<std::string>& args) {
  model::JsonValue help;
  std::string error;
  if (!app::composed_help(args, help, error)) return usage_error(error, "run gda --help");
  app::CommandContext context;
  context.pretty = std::find(args.begin(), args.end(), "--pretty") != args.end();
  app::write_payload(context, std::move(help), "help", true);
  return 0;
}

int run_composed_command(const std::vector<std::string>& args) {
  std::vector<std::string> globals;
  std::vector<std::string> step;
  bool batch = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto& arg = args[i];
    if (arg == "--batch") {
      if (batch) return usage_error("duplicate --batch", "run gda --help");
      batch = true;
      continue;
    }
    const auto eq = arg.find('=');
    spec::FlagType type;
    const bool test_local = !args.empty() && args[0] == "test" &&
                            (arg.substr(0, eq) == "--format" || arg.substr(0, eq) == "--timeout");
    if (spec::global_flag_type(arg.substr(0, eq), type) && !test_local) {
      globals.push_back(arg);
      if (type != spec::FlagType::kBoolean && eq == std::string::npos) {
        if (i + 1 >= args.size() || args[i + 1].rfind("-", 0) == 0) return usage_error("missing value for " + arg, "run gda --help");
        globals.push_back(args[++i]);
      }
    } else {
      step.push_back(arg);
    }
  }
  spec::OptionsView options;
  spec::ParseFailure failure;
  if (!spec::parse_global_options(globals, options, failure)) return usage_error(failure.message, failure.suggestion);
  for (const auto& option : options.values()) {
    if (option.name != "--wait" && option.name != "--auth-timeout" && option.name != "--timeout") continue;
    if (option.name == "--wait" && (option.text == "true" || option.text == "0")) continue;
    char* end = nullptr;
    const double millis = std::strtod(option.text.c_str(), &end) * 1000.0;
    const int limit = std::numeric_limits<int>::max() / (option.name == "--auth-timeout" ? 5 : 1);
    if (*end != '\0' || !(millis >= 1 && millis <= limit)) {
      return usage_error("invalid duration for " + option.name, "specify seconds");
    }
  }
  if ((options.has("--help") && !(args.size() > 1 && args[0] == "test")) ||
      (batch && (!step.empty() || options.has("--version")))) {
    return usage_error("unexpected command or option", "run gda --help");
  }
  if (options.boolean("--version")) {
    return platform::write_stdout(model::version_envelope_line(GDA_VERSION)) ? 0 : 3;
  }
  const auto installation = services::target::executable_installation();
  if (!installation.error.empty()) return usage_error(installation.error, "reinstall GDA into this project to repair the project installation marker");
  std::vector<std::string> log_argv;
  log_argv.push_back("gda");
  log_argv.insert(log_argv.end(), args.begin(), args.end());
  services::journal::CliLogScope log_scope(installation.project_root, log_argv);
  const auto cli_home = cli_home_path(services::target::plugin_index_root());
  const auto context = make_context(cli_home, options);
  if (!batch && !step.empty() && step[0] == "discover") {
    std::vector<std::string> discover_args(step.begin() + 1, step.end());
    std::string discover_backend;
    if (options.option_text("backend", discover_backend)) {
      discover_args.push_back("--backend");
      discover_args.push_back(discover_backend);
    }
    std::string discover_format;
    if (options.option_text("formatText", discover_format)) {
      discover_args.push_back("--format");
      discover_args.push_back(discover_format);
    }
    std::string discover_id;
    if (options.option_text("id", discover_id)) {
      discover_args.push_back("--instance");
      discover_args.push_back(discover_id);
    }
    return log_scope.finish(discover_command(context, discover_args));
  }
  if (!batch && !step.empty() && step[0] == "commands") {
    std::string verb;
    std::string dimension;
    bool has_verb = false;
    bool has_dimension = false;
    for (std::size_t i = 1; i < step.size(); ++i) {
      const auto& arg = step[i];
      const auto eq = arg.find('=');
      const std::string key = eq == std::string::npos ? arg : arg.substr(0, eq);
      if (key != "--verb" && key != "--dimension") {
        return log_scope.finish(usage_error("unexpected commands argument", "run gda commands"));
      }
      std::string value;
      if (eq != std::string::npos) {
        value = arg.substr(eq + 1);
      } else if (i + 1 < step.size()) {
        value = step[++i];
      }
      if (value.empty() || value.rfind("--", 0) == 0) {
        return log_scope.finish(usage_error("missing value for " + key, "run gda commands"));
      }
      if (key == "--verb") {
        if (has_verb) return log_scope.finish(usage_error("duplicate option --verb", "run gda commands"));
        verb = value;
        has_verb = true;
      } else {
        if (has_dimension) return log_scope.finish(usage_error("duplicate option --dimension", "run gda commands"));
        dimension = value;
        has_dimension = true;
      }
    }
    model::JsonValue manifest;
    std::string error;
    if (!app::composed_manifest_filter(verb, dimension, manifest, error)) {
      return log_scope.finish(usage_error(error, "run gda commands"));
    }
    app::write_payload(context, std::move(manifest), "commands", true);
    return log_scope.finish(0);
  }
  if (!batch && !step.empty() && step[0] == "log") {
    if (step.size() > 1 && step[1] == "status") {
      return log_scope.finish(
          app::log_status_command(context, std::vector<std::string>(step.begin() + 2, step.end())));
    }
    if (step.size() > 1 && step[1] == "stream") {
      return log_scope.finish(
          app::log_stream_command(context, std::vector<std::string>(step.begin() + 2, step.end())));
    }
    return log_scope.finish(app::log_tail_command(context, std::vector<std::string>(step.begin() + 1, step.end())));
  }
  if (!batch && !step.empty() && step[0] == "task") {
    if (step.size() != 3 || step[1] != "get" || step[2].empty() || step[2].rfind("--", 0) == 0) {
      return log_scope.finish(usage_error("expected task get ID", "run gda task --help"));
    }
    return log_scope.finish(app::query_task(context, step[2]));
  }
  if (!batch && !step.empty() && step[0] == "test") {
    return log_scope.finish(app::test_command(context, step));
  }
  if (!batch && !step.empty() && step[0] == "driver") {
    const std::string sub = step.size() > 1 ? step[1] : "status";
    std::vector<std::string> positional;
    if (step.size() > 2) positional.assign(step.begin() + 2, step.end());
    return log_scope.finish(app::driver_command(context, sub, positional));
  }
  std::string backend;
  if (!options.option_text("backend", backend) && !spec::backend_from_environment(backend)) {
    backend = app::default_backend(cli_home);
  }
  if (!backends::find_backend(backend)) return log_scope.finish(usage_error("unknown backend: " + backend, "run gda driver list"));
  const bool dry_run = options.boolean("--dry-run");
  if (batch) return log_scope.finish(run_batch(context, backend, dry_run));
  app::Program program;
  const int code = append_step(context, program, std::move(step), backend);
  if (code != 0) return log_scope.finish(code);
  return log_scope.finish(finish_program(context, std::move(program), dry_run));
}

}  // namespace

int main(int argc, char** argv) {
  gda::cli::platform::configure_binary_stdio();
  gda::cli::platform::install_interrupt_handler();
  std::vector<std::string> args = gda::cli::platform::command_line_arguments(argc, argv);
  if (!args.empty()) args.erase(args.begin());

  if (args.empty() || (std::find(args.begin(), args.end(), "--help") != args.end() &&
                       !(args.size() > 1 && args[0] == "test"))) return show_help(args);

  if (!args.empty() && args[0] == "--apply-update") {
    gda::cli::services::update::ApplyFlags flags;
    std::string parse_error;
    std::vector<std::string> apply_args(args.begin() + 1, args.end());
    if (!gda::cli::services::update::parse_apply_flags(apply_args, flags, parse_error)) {
      gda::cli::platform::write_stderr("[gda] " + parse_error + "\n");
      return 2;
    }
    const std::string plugin_root = gda::cli::services::target::plugin_index_root();
    std::string executable;
    gda::cli::platform::process_executable_path(executable);
    return gda::cli::services::update::apply_update(flags, plugin_root, executable, 0);
  }

  {
    std::string executable;
    if (gda::cli::platform::process_executable_path(executable)) {
      gda::cli::services::update::cleanup_stale_new_files(executable);
    }
  }

  return run_composed_command(args);
}
