#include "app/composed_manifest.hpp"

#include "backends/backend.hpp"
#include "spec/invocation_plan.hpp"

namespace gda {
namespace cli {
namespace app {

model::JsonValue composed_manifest() {
  model::JsonValue out = model::JsonValue::object();
  out.set("schema_version", model::JsonValue::number(1.0));
  out.set("surface", model::JsonValue::string("composed"));

  model::JsonValue commands = model::JsonValue::array();
  commands.push(model::JsonValue::string("driver list"));
  commands.push(model::JsonValue::string("driver describe"));
  commands.push(model::JsonValue::string("driver status"));
  commands.push(model::JsonValue::string("driver use"));
  for (std::size_t i = 0; i < spec::kVerbCount; ++i) commands.push(model::JsonValue::string(spec::kVerbNames[i]));
  out.set("commands", commands);

  model::JsonValue groups = model::JsonValue::array();
  groups.push(model::JsonValue::string("driver"));
  out.set("groups", groups);

  model::JsonValue flags = model::JsonValue::array();
  const char* const names[] = {"--backend", "--scene", "--resource", "--object-id", "--memory", "--class", "--singleton", "--monitor", "--group", "--logs", "--debugger", "--docs", "--process", "--property", "--method", "--signal", "--what", "--value", "--args", "--type-hint", "--confirm", "--timeout", "--format", "--pretty", "--raw", "--help", "--version", "--offline", "--ci", "--detach", "--rollback", "--tail", "--cursor", "--reason", "--progress", "--limit", "--level", "--since", "--skill-file", "--path", "--prune", "--with-csharp-runtime", "--format", "--save", "--dest", "--project", "--id", "--socket", "--args-file", "--dir", "--target", "--after-frames", "--when", "--scale", "--type", "--parent", "--props", "--extends", "--source", "--dry-run", "--new-name", "--to", "--group", "--pattern", "--max-depth", "--include-properties", "--include-groups", "--include-index", "--verify", "--hash", "--overwrite", "--force", "--ci", "--rename", "--move", "--script", "--stop", "--schema-version", "--ok", "--data", "--error", "--meta", "--warnings", "--label", "--junit", "--section", "--skill", "--version", "--patch", "--scripts", "--source", "--script", "--to", "--directory", "--from", "--node", "--signal", "--method", "--name", "--load", "--interval", "--type-hint", "--value", "--property", "--args", "--what", "--property", "--save", "--dir", "--target", "--parent", "--props", "--owner", "--groups", "--connections", "--spec", "--curve", "--max-depth", "--pattern", "--group", "--include-properties", "--include-groups", "--include-index", "--verify", "--hash", "--path", "--dest", "--new-directory", "--overwrite", "--confirm", "--type", "--signal", "--from", "--query", "--all-projects", "--headless", "--action", "--shard", "--retries", "--coverage", "--wait", "--detach", "--cursor", "--level", "--source", "--since", "--limit", "--tail", "--timeout", "--format", "--pretty", "--raw", "--slow", "--mode", "--event", "--report-file", "--cmd", "--member"};
  for (const char* name : names) flags.push(model::JsonValue::string(name));
  out.set("flags", flags);
  out.set("aliases", model::JsonValue::array());
  model::JsonValue top_migrations = model::JsonValue::array();
  model::JsonValue top_migration = model::JsonValue::object();
  top_migration.set("from", model::JsonValue::string("--tool"));
  top_migration.set("to", model::JsonValue::string("--backend"));
  top_migration.set("reason", model::JsonValue::string("backend selection uses an explicit flag"));
  top_migrations.push(top_migration);
  model::JsonValue json_migration = model::JsonValue::object();
  json_migration.set("from", model::JsonValue::string("--json"));
  json_migration.set("to", model::JsonValue::string("--format json"));
  json_migration.set("reason", model::JsonValue::string("one output format flag"));
  top_migrations.push(json_migration);
  out.set("flag_migrations", top_migrations);

  model::JsonValue contract = model::JsonValue::object();
  contract.set("commands", commands);
  contract.set("groups", groups);
  contract.set("reachable_groups", groups);
  contract.set("flags", flags);
  contract.set("global_flags", flags);
  model::JsonValue status = model::JsonValue::array();
  status.push(model::JsonValue::string("ok"));
  status.push(model::JsonValue::string("error"));
  contract.set("status_fields", status);
  contract.set("command_paths", commands);
  model::JsonValue migrations = model::JsonValue::array();
  model::JsonValue migration = model::JsonValue::object();
  migration.set("from", model::JsonValue::string("--tool"));
  migration.set("to", model::JsonValue::string("--backend"));
  migration.set("reason", model::JsonValue::string("backend selection uses an explicit flag"));
  migrations.push(migration);
  model::JsonValue json_migration2 = model::JsonValue::object();
  json_migration2.set("from", model::JsonValue::string("--json"));
  json_migration2.set("to", model::JsonValue::string("--format json"));
  json_migration2.set("reason", model::JsonValue::string("one output format flag"));
  migrations.push(json_migration2);
  contract.set("flag_migrations", migrations);
  model::JsonValue envelope_keys = model::JsonValue::array();
  const char* const envelope_names[] = {"schema_version", "ok", "command", "data", "error", "meta", "warnings"}; 
  for (const char* name : envelope_names) envelope_keys.push(model::JsonValue::string(name));
  contract.set("envelope_keys", envelope_keys);
  contract.set("actions", commands);
  model::JsonValue exit_codes = model::JsonValue::object();
  const char* const code_names[] = {"0", "1", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "-32000", "-32602", "-32601"};
  const double code_values[] = {0, 1, 2, 2, 2, 1, 2, 2, 2, 4, 1, 2, 1, 1, 1, 1, 1, 1, 1};
  for (std::size_t i = 0; i < 19; ++i) exit_codes.set(code_names[i], model::JsonValue::number(code_values[i]));
  contract.set("gcp_exit_codes", exit_codes);
  contract.set("envelope_version", model::JsonValue::number(1.0));
  contract.set("ipc_protocol", model::JsonValue::string("gda-ipc-v1"));
  contract.set("ipc_version", model::JsonValue::number(1.0));

  out.set("contract", contract);
  return out;
}

}  // namespace app
}  // namespace cli
}  // namespace gda
