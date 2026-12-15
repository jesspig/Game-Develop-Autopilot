#include <iostream>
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
#include "services/target/plugin_index.hpp"
#include "services/update/apply.hpp"
#include "spec/composed_tokens.hpp"
#include "spec/parse_global_options_ext.hpp"
#include "spec/parse_options.hpp"

namespace {

using gda::cli::model::EnvelopeMeta;
using gda::cli::model::ExitCode;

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
  std::string home;
  if (gda::cli::platform::env_get_non_empty("GDA_CLI_HOME", home)) {
    return gda::cli::platform::path_absolute(home);
  }
  return gda::cli::platform::path_join(plugin_root, "cli");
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

std::vector<std::string> global_args_for(const std::vector<std::string>& args) {
  std::vector<std::string> out;
  bool only_positionals = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& token = args[i];
    if (token == "--") {
      only_positionals = true;
      out.push_back(token);
      continue;
    }
    if (!only_positionals && !token.empty() && token[0] == '-') {
      const std::size_t eq = token.find('=');
      std::string name = eq == std::string::npos ? token : token.substr(0, eq);
      while (!name.empty() && name[0] == '-') name.erase(name.begin());
      if (gda::cli::spec::is_composed_option(name)) {
        if (eq == std::string::npos && name != "confirm" && i + 1 < args.size() &&
            (args[i + 1].empty() || args[i + 1][0] != '-')) {
          ++i;
        }
        continue;
      }
    }
    out.push_back(token);
  }
  return out;
}

int confirmation_error(const std::string& message, const std::string& suggestion) {
  const gda::cli::model::JsonValue envelope = gda::cli::model::failure_envelope(
      "", gda::cli::model::ExitCode::kConfirmationRequired, message, false, suggestion, nullptr, EnvelopeMeta());
  std::string text = gda::cli::model::render_json(envelope, false);
  text.push_back('\n');
  gda::cli::platform::write_stdout(text);
  gda::cli::platform::write_stderr("[gda] " + message + "\n");
  return gda::cli::model::exit_value(gda::cli::model::ExitCode::kConfirmationRequired);
}

}  // namespace

int run_composed_command(std::vector<std::string> args) {
  std::string env_backend;
  if (gda::cli::spec::backend_from_environment(env_backend)) {
    bool backend_arg = false;
    for (const std::string& arg : args) {
      if (arg == "--backend" || arg.rfind("--backend=", 0) == 0) { backend_arg = true; break; }
    }
    if (!backend_arg) {
      std::vector<std::string> env_args = {"--backend", env_backend};
      for (const std::string& arg : args) env_args.push_back(arg);
      args = std::move(env_args);
    }
  }

  gda::cli::spec::OptionsView options;
  gda::cli::spec::ParseFailure failure;
  if (!gda::cli::spec::parse_global_options(global_args_for(args), options, failure)) return usage_error(failure.message, failure.suggestion);

  if (options.boolean("--version")) {
    return gda::cli::platform::write_stdout(gda::cli::model::version_envelope_line(GDA_VERSION)) ? 0 : 3;
  }

  const std::string plugin_root = gda::cli::services::target::plugin_index_root();
  const std::string cli_home = cli_home_path(plugin_root);

  if (!options.positionals().empty() && options.positionals()[0] == "commands") {
    const gda::cli::model::JsonValue payload = gda::cli::model::success_envelope("commands", gda::cli::app::composed_manifest(), EnvelopeMeta(), gda::cli::model::JsonValue::array());
    std::string text = gda::cli::model::render_json(payload, options.boolean("--pretty"));
    text.push_back('\n');
    gda::cli::platform::write_stdout(text);
    return 0;
  }

  if (!options.positionals().empty() && options.positionals()[0] == "driver") {
    std::vector<std::string> positional(options.positionals().begin() + 1, options.positionals().end());
    const std::string sub = positional.empty() ? std::string("status") : positional[0];
    if (!positional.empty()) positional.erase(positional.begin());
    return gda::cli::app::driver_command(make_context(cli_home, options), sub, positional);
  }

  gda::cli::spec::ComposedParseResult parsed = gda::cli::spec::parse_composed(args);
  if (!parsed.ok) return usage_error(parsed.error, parsed.suggestion);
  if (!parsed.plan.confirm && gda::cli::spec::is_high_risk_verb(parsed.plan.verb)) {
    return confirmation_error("confirmation required for " + gda::cli::spec::verb_name(parsed.plan.verb),
                              "pass --confirm to run this verb");
  }

  std::string backend = parsed.plan.backend;
  if (backend.empty()) backend = gda::cli::app::default_backend(cli_home);
  if (gda::cli::backends::find_backend(backend) == nullptr) return usage_error("unknown backend: " + backend, "run gda driver list");
  parsed.plan.backend = backend;

  return gda::cli::app::execute_composed(make_context(cli_home, options), parsed.plan);
}

bool split_batch_line(const std::string& line, std::vector<std::string>& out) {
  out.clear();
  std::size_t begin = 0;
  while (begin < line.size() && (line[begin] == ' ' || line[begin] == '\t')) ++begin;
  std::size_t end = line.size();
  while (end > begin && (line[end - 1] == ' ' || line[end - 1] == '\t' || line[end - 1] == '\r')) --end;
  if (begin >= end) {
    return true;
  }
  const std::string trimmed = line.substr(begin, end - begin);
  if (trimmed[0] == '[') {
    gda::cli::model::JsonValue doc;
    std::string error;
    if (!gda::cli::model::parse_json(trimmed, doc, error) || !doc.is_array()) {
      return false;
    }
    for (const gda::cli::model::JsonValue& item : doc.items()) {
      if (!item.is_string()) {
        return false;
      }
      out.push_back(item.as_string());
    }
    return true;
  }
  std::string current;
  for (const char c : trimmed) {
    if (c == ' ' || c == '\t') {
      if (!current.empty()) {
        out.push_back(current);
        current.clear();
      }
    } else {
      current.push_back(c);
    }
  }
  if (!current.empty()) {
    out.push_back(current);
  }
  return true;
}

int run_batch_commands() {
  std::string line;
  int first_failure = 0;
  while (std::getline(std::cin, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    std::vector<std::string> cmd_args;
    if (!split_batch_line(line, cmd_args)) {
      gda::cli::platform::write_stderr("[gda] batch: invalid line: " + line + "\n");
      if (first_failure == 0) {
        first_failure = 3;
      }
      continue;
    }
    if (cmd_args.empty()) {
      continue;
    }
    const int code = run_composed_command(cmd_args);
    if (code != 0 && first_failure == 0) {
      first_failure = code;
    }
  }
  return first_failure;
}
int main(int argc, char** argv) {
  gda::cli::platform::configure_binary_stdio();
  gda::cli::platform::install_interrupt_handler();
  std::vector<std::string> args = gda::cli::platform::command_line_arguments(argc, argv);
  if (!args.empty()) args.erase(args.begin());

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
  if (!args.empty() && args[0] == "--batch") {
    return run_batch_commands();
  }

  return run_composed_command(args);
}