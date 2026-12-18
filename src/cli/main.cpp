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
#include "app/output.hpp"
#include "backends/backend.hpp"
#include "model/envelope.hpp"
#include "model/json_parse.hpp"
#include "model/exit_codes.hpp"
#include "model/version_output.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "platform/stdio.hpp"
#include "services/session/daemon.hpp"
#include "services/store/registry.hpp"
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

gda::cli::services::target::TargetContext build_target_context(const std::string& cli_home) {
  gda::cli::services::target::TargetContext context;
  context.find_by_id = [cli_home](std::string_view id, gda::cli::services::target::InstanceEntry& out) {
    gda::cli::services::store::RegistryEntry entry;
    if (!gda::cli::services::store::registry_find_by_id(cli_home, id, entry)) return false;
    out.id = entry.id;
    out.project = entry.project;
    out.port = entry.instance_port > 0 ? entry.instance_port : entry.port;
    out.pid = entry.pid;
    std::int64_t started = 0;
    if (gda::cli::platform::clock_parse_iso_millis(entry.started_at, started)) out.started_at = started;
    return true;
  };
  context.find_live_by_project = [cli_home](std::string_view project,
                                            gda::cli::services::target::InstanceEntry& out) {
    gda::cli::services::store::RegistryEntry entry;
    if (!gda::cli::services::store::registry_find_live_by_project(cli_home, project, entry)) return false;
    out.id = entry.id;
    out.project = entry.project;
    out.port = entry.instance_port > 0 ? entry.instance_port : entry.port;
    out.pid = entry.pid;
    std::int64_t started = 0;
    if (gda::cli::platform::clock_parse_iso_millis(entry.started_at, started)) out.started_at = started;
    return true;
  };
  return context;
}

std::string cli_home_path(const std::string& plugin_root) {
  return gda::cli::services::target::cli_home_for_plugin_root(plugin_root);
}

gda::cli::app::CommandContext make_context(const std::string& cli_home,
                                             const gda::cli::spec::OptionsView& options) {
  gda::cli::app::CommandContext context;
  context.options = &options;
  context.cwd = current_directory();
  context.plugin_root = gda::cli::services::target::plugin_index_root();
  context.cli_home = cli_home;
  context.targets = build_target_context(cli_home);
  context.pretty = options.boolean("--pretty");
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

int append_step(const app::CommandContext& context, app::Program& program,
                std::vector<std::string> args, const std::string& backend) {
  const bool batch = program.command == "batch";
  const auto fail = [&](const std::string& message, const std::string& suggestion = "run gda --help") {
    const auto prefix = batch ? "step " + std::to_string(program.count + 1) + ": " : "";
    return app::report_failure(context, program.command, prefix + message, suggestion, 3, false, true);
  };
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto name = args[i].substr(0, args[i].find('='));
    spec::FlagType type;
    if (batch && spec::global_flag_type(name, type)) return fail(name + " belongs outside batch steps");
    if (name != "--args-file") continue;
    std::string path;
    if (args[i] == name) {
      if (i + 1 >= args.size() || args[i + 1].rfind("--", 0) == 0) return fail("missing --args-file path");
      path = args[i + 1];
      args.erase(args.begin() + i + 1);
    } else {
      path = args[i].substr(name.size() + 1);
    }
    std::string content;
    std::string error;
    if (path.empty() || !platform::fs_read_file(path, content, error)) return fail("cannot read --args-file");
    if (content.find('\0') != std::string::npos) return fail("invalid --args-file content");
    args[i] = "--args=" + content;
  }
  auto parsed = spec::parse_composed(args);
  if (!parsed.ok) return fail(parsed.error, parsed.suggestion);
  parsed.plan.backend = backend;
  return program.append(context, parsed.plan);
}

int run_batch(const app::CommandContext& context, const std::string& backend) {
  app::Program program;
  program.command = "batch";
  std::string line;
  while (std::getline(std::cin, line)) {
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
  return app::execute_composed(context, std::move(program));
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
    if (spec::global_flag_type(arg.substr(0, eq), type)) {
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
  if (options.has("--help") || (batch && (!step.empty() || options.has("--version")))) {
    return usage_error("unexpected command or option", "run gda --help");
  }
  if (options.boolean("--version")) {
    return platform::write_stdout(model::version_envelope_line(GDA_VERSION)) ? 0 : 3;
  }
  const auto installation = services::target::executable_installation();
  if (!installation.error.empty()) return usage_error(installation.error, "reinstall GDA in this project or use the global CLI for global projects");
  if (installation.project_local) {
    std::string requested_project;
    if (options.option_text("project", requested_project)) {
      const std::string requested_key = gda::cli::platform::path_key(gda::cli::platform::path_absolute(requested_project));
      const std::string owner_key = gda::cli::platform::path_key(installation.project_root);
      if (requested_key != owner_key) {
        return usage_error("this project-local CLI belongs to " + installation.project_root + "; use that project's CLI or the global CLI", "use the CLI installed under the target project or explicitly select a global installation");
      }
    }
  }
  const auto cli_home = cli_home_path(services::target::plugin_index_root());
  const auto context = make_context(cli_home, options);
  if (!batch && !step.empty() && step[0] == "commands") {
    if (step.size() != 1) return usage_error("unexpected commands argument", "run gda commands");
    app::write_payload(context, app::composed_manifest(), "commands", true);
    return 0;
  }
  if (!batch && !step.empty() && step[0] == "task") {
    if (step.size() != 3 || step[1] != "get" || step[2].empty() || step[2].rfind("--", 0) == 0) {
      return usage_error("expected task get ID", "run gda task --help");
    }
    return app::query_task(context, step[2]);
  }
  if (!batch && !step.empty() && step[0] == "driver") {
    const std::string sub = step.size() > 1 ? step[1] : "status";
    std::vector<std::string> positional;
    if (step.size() > 2) positional.assign(step.begin() + 2, step.end());
    return app::driver_command(context, sub, positional);
  }
  std::string backend;
  if (!options.option_text("backend", backend) && !spec::backend_from_environment(backend)) {
    backend = app::default_backend(cli_home);
  }
  if (!backends::find_backend(backend)) return usage_error("unknown backend: " + backend, "run gda driver list");
  if (batch) return run_batch(context, backend);
  app::Program program;
  const int code = append_step(context, program, std::move(step), backend);
  if (code != 0) return code;
  return app::execute_composed(context, std::move(program));
}

}  // namespace

int main(int argc, char** argv) {
  gda::cli::platform::configure_binary_stdio();
  gda::cli::platform::install_interrupt_handler();
  std::vector<std::string> args = gda::cli::platform::command_line_arguments(argc, argv);
  if (!args.empty()) args.erase(args.begin());

  if (args.empty() || std::find(args.begin(), args.end(), "--help") != args.end()) return show_help(args);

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
  if (!args.empty() &&
      (args[0] == "--gda-daemon-run" || args[0] == "--gda-daemon-start" ||
       args[0] == "--gda-daemon-stop" || args[0] == "--gda-daemon-status")) {
    return gda::cli::services::session::daemon_main_command(args);
  }

  {
    std::string executable;
    if (gda::cli::platform::process_executable_path(executable)) {
      gda::cli::services::update::cleanup_stale_new_files(executable);
    }
  }

  return run_composed_command(args);
}