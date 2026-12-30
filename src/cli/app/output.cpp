#include "app/output.hpp"

#include <cstdlib>
#include <string>

#include "model/envelope.hpp"
#include "model/exit_codes.hpp"
#include "model/json_parse.hpp"
#include "platform/platform.hpp"

namespace gda {
namespace cli {
namespace app {
namespace {

model::EnvelopeMeta envelope_meta(const CommandContext& context) {
  model::EnvelopeMeta meta;
  if (context.options != nullptr) {
    context.options->option_text("id", meta.instance_id);
    context.options->option_text("project", meta.project);
  }
  return meta;
}

}  // namespace

void error_line(std::string_view message) {
  std::string line = "[gda] ";
  line += message;
  line.push_back('\n');
  gda::cli::platform::write_stderr(line);
}

void write_payload_meta(const CommandContext& context, model::JsonValue payload, std::string_view command, bool ok,
                        const model::EnvelopeMeta& meta) {
  model::JsonValue envelope = model::normalize_envelope(payload, command, meta, ok);
  model::project_envelope_data(envelope, context.fields);
  std::string text = model::render_json(envelope, context.pretty);
  text.push_back('\n');
  if (!gda::cli::platform::write_stdout(text)) {
    error_line("cannot write stdout");
    std::exit(model::exit_value(model::ExitCode::kUsage));
  }
}

void write_payload(const CommandContext& context, model::JsonValue payload, std::string_view command, bool ok) {
  write_payload_meta(context, std::move(payload), command, ok, envelope_meta(context));
}

int report_failure(const CommandContext& context, std::string_view command, const std::string& message,
                   const std::string& suggestion, int exit_code, bool request_sent, bool,
                   const model::JsonValue* details) {
  const model::ExitCode code =
      exit_code == 3
          ? model::ExitCode::kUsage
          : (exit_code == 4 ? model::ExitCode::kConfirmationRequired
                            : (exit_code == 130 ? model::ExitCode::kInterrupted
                                                : (exit_code == 1 ? model::ExitCode::kToolFailure
                                                                  : model::ExitCode::kTransport)));
  const model::JsonValue envelope = model::failure_envelope(command, code, message, request_sent, suggestion,
                                                            details, envelope_meta(context));
  std::string text = model::render_json(envelope, context.pretty);
  text.push_back('\n');
  if (!gda::cli::platform::write_stdout(text)) {
    error_line("cannot write stdout");
    std::exit(model::exit_value(model::ExitCode::kUsage));
  }
  error_line(message);
  if (!suggestion.empty()) {
    std::string line = "[gda] suggestion: ";
    line += suggestion;
    line.push_back('\n');
    gda::cli::platform::write_stderr(line);
  }
  return exit_code;
}

}  // namespace app
}  // namespace cli
}  // namespace gda