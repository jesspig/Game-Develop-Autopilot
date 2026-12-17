#include "app/composed_manifest.hpp"

#include "backends/variant_bridge.hpp"
#include "spec/composed_tokens.hpp"
#include "spec/global_flags.hpp"

namespace gda::cli::app {
namespace {

using model::JsonValue;
using composition::Rule;
using composition::Verb;

JsonValue text(std::string_view value) { return JsonValue::string(std::string(value)); }

template <typename Range>
JsonValue strings(const Range& names) {
  auto result = JsonValue::array();
  for (auto name : names) result.push(text(name));
  return result;
}

std::string_view args_help(Verb verb) {
  switch (verb) {
    case Verb::kTree: return "Optional max_depth and max_nodes limit traversal.";
    case Verb::kFile: return R"({"action":"read"} or {"action":"write","content":"..."}. Defaults to read.)";
    case Verb::kExec: return R"(Use {"code":"return root.name"} on --scene or {"code":"return 1"} on --runtime.)";
    case Verb::kTxn: return "Set action to undo, redo or status. Defaults to status.";
    case Verb::kCreate: return R"({"parent":".","name":"Player"}. Omit parent to use the scene root or create a new root.)";
    case Verb::kSave: return R"({"path":"res://Main.tscn"} with --scene . or pass the path as --scene.)";
    default: return "Positional arguments as a JSON array.";
  }
}

JsonValue locator_details(const Rule& rule, std::string_view ref) {
  auto details = JsonValue::object();
  details.set("confirm", JsonValue::boolean(rule.requires_confirmation(ref)));
  if (ref == "runtime") {
    const bool query = rule.verb == Verb::kGet;
    if (!query) {
      details.set("local_ops", strings(composition::local_debug_operations));
      details.set("game_ops", strings(composition::runtime_operations));
      details.set("args_help", text(R"(Pass {"op":"session"} to discover sessions, {"op":"status"} for game state or {"code":"return 1"} for a trusted script.)"));
    }
    details.set("target", text(query ? "request_id" : "session_id"));
    details.set("usage", text(query ? "gda get --runtime REQUEST_ID"
                                    : R"(gda exec --runtime SESSION_ID --args '{"code":"return 1"}' --confirm)"));
    details.set("result", text(query ? "Poll a positive request ID. A completed response is consumed once."
                                     : "Submit to a nonnegative session ID. Poll request_id with get --runtime. Local session, log and breakpoints operations return immediately."));
  } else if (ref == "managed") {
    details.set("target", text("scene_node_path"));
    details.set("member_required", JsonValue::boolean(!rule.valid_member(ref, {}, {})));
    if (rule.verb == Verb::kList) details.set("what", strings(composition::managed_kinds));
    if (rule.verb == Verb::kCall) details.set("max_args", JsonValue::number(composition::managed_arg_limit));
  }
  return details;
}

JsonValue describe(const Rule& rule) {
  auto out = JsonValue::object();
  out.set("verb", text(rule.name));
  out.set("ref_dimensions", strings(rule.refs));
  out.set("members", strings(rule.members));
  out.set("member_required", JsonValue::boolean(rule.member_required));
  out.set("value_required", JsonValue::boolean(rule.value_required));
  out.set("confirm", JsonValue::boolean(rule.confirm));
  auto confirm_refs = JsonValue::array();
  auto locators = JsonValue::object();
  for (auto ref : rule.refs) {
    if (rule.requires_confirmation(ref)) confirm_refs.push(text(ref));
    if (ref == "managed" || ref == "runtime") locators.set(std::string(ref), locator_details(rule, ref));
  }
  if (locators.size()) out.set("locator_overrides", std::move(locators));
  out.set("confirm_refs", std::move(confirm_refs));
  if (rule.args != composition::Args::None) {
    out.set("args", text(rule.args == composition::Args::Object ? "object" : "array"));
    out.set("args_required", JsonValue::boolean(rule.args_required));
    out.set("args_help", text(args_help(rule.verb)));
  }
  if (rule.accepts_member("what")) out.set("what", strings(composition::list_kinds));
  auto flags = JsonValue::array();
  for (const auto& flag : spec::composed_flags) {
    if (flag.accepts(rule)) flags.push(text("--" + std::string(flag.name)));
  }
  out.set("flags", std::move(flags));
  return out;
}

constexpr auto batch_help = "gda --batch reads one JSON argv array per line. Put global options outside the batch. "
                            "Confirm each step separately. Bind a result with --as NAME, then use --memory NAME "
                            "for an object or {\"$ref\":\"NAME\"} in --value or --args.";

JsonValue command_names() {
  auto commands = strings(composition::Names{"help", "commands", "task get", "driver list", "driver describe", "driver status", "driver use"});
  for (const auto& rule : composition::rules) commands.push(text(rule.name));
  return commands;
}

}

bool composed_help(const std::vector<std::string>& args, JsonValue& out, std::string& error) {
  error.clear();
  out = JsonValue::object();
  if (args.size() >= 2) {
    const bool shorthand = args.front() != "help" && args.front() != "--help" && args.back() == "--help";
    const auto& topic = args[shorthand ? 0 : 1];
    if (topic == "task" || topic == "driver" || topic == "commands" || topic == "help") {
      const std::string sub = args.size() == 3 ? args[shorthand ? 1 : 2] : "";
      auto usage = JsonValue::array();
      for (const auto& entry : std::initializer_list<std::pair<std::string, std::string>>{
          {"task get", "ID [--wait SECONDS]  Fetch a submitted program without running it again."},
          {"driver list", "List available backends."},
          {"driver describe", "[BACKEND]  Show valid verb and locator combinations."},
          {"driver status", "Show the default backend."},
          {"driver use", "BACKEND  Set the default backend."},
          {"commands", "Print the complete machine-readable grammar."},
          {"help", "[VERB] [--FLAG]  Discover commands and options."}}) {
        if (entry.first == topic + " " + sub || (sub.empty() && entry.first.substr(0, entry.first.find(' ')) == topic))
          usage.push(text("gda " + entry.first + " " + entry.second));
      }
      if (args.size() > 3 || !usage.size()) { error = "unknown help topic"; return false; }
      out.set("usage", std::move(usage));
      return true;
    }
  }
  const Rule* rule = nullptr;
  std::string flag;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto& token = args[i];
    if ((i == 0 && (token == "help" || token == "--help")) ||
        (i == 1 && token == "--help" && rule)) continue;
    if (token == "--pretty" && i + 1 == args.size() && (i > 1 || !flag.empty())) continue;
    if (!flag.empty()) { error = "unexpected argument: " + token; return false; }
    if (token.rfind("--", 0) == 0) { flag = token; continue; }
    if (rule) { error = "unexpected argument: " + token; return false; }
    rule = composition::find_rule(token);
    if (!rule) { error = "unknown verb: " + token; return false; }
  }
  if (flag.empty()) {
    if (rule) {
      out = describe(*rule);
      out.set("usage", text("Choose one locator and at most one member. Run gda help " + std::string(rule->name) + " --flag for details."));
    } else {
      out.set("usage", text("gda <verb> --<locator> TARGET [options]"));
      out.set("commands", command_names());
      out.set("help", text("gda help <verb> | gda help --flag | gda help <verb> --flag | gda commands"));
      out.set("--batch", text(batch_help));
    }
    return true;
  }
  out.set("flag", text(flag));
  if (rule) out.set("verb", text(rule->name));
  if (flag == "--batch" && !rule) { out.set("description", text(batch_help)); return true; }
  for (const auto& global : spec::global_flags) {
    if (flag != global.name) continue;
    out.set("description", text(global.description));
    out.set("type", text(global.type == spec::FlagType::kBoolean ? "boolean" : "string"));
    return true;
  }
  for (const auto& option : spec::composed_flags) {
    if (flag.substr(2) != option.name) continue;
    if (rule && !option.accepts(*rule)) { error = "unsupported option for " + std::string(rule->name) + ": " + flag; return false; }
    out.set("description", text(option.description));
    if (flag == "--type-hint") out.set("choices", strings(backends::kVariantTypeNames));
    if (flag == "--what") out.set("choices", strings(composition::list_kinds));
    if (!rule) {
      auto verbs = JsonValue::array();
      for (const auto& candidate : composition::rules) if (option.accepts(candidate)) verbs.push(text(candidate.name));
      out.set("verbs", std::move(verbs));
    } else if (option.role == spec::FlagRole::Args) {
      out.set("args", text(rule->args == composition::Args::Array ? "array" : "object"));
      out.set("required", JsonValue::boolean(rule->args_required));
      out.set("args_help", text(args_help(rule->verb)));
    } else if (option.role == spec::FlagRole::Ref) {
      auto details = locator_details(*rule, option.name);
      for (const auto& item : details.members()) out.set(item.first, item.second);
    } else if (option.role == spec::FlagRole::Confirm) {
      out.set("confirm_refs", *describe(*rule).find("confirm_refs"));
    }
    return true;
  }
  error = "unknown option: " + flag;
  return false;
}

JsonValue composed_manifest() {
  auto out = JsonValue::object();
  out.set("schema_version", JsonValue::number(1.0));
  out.set("surface", text("composed"));
  auto commands = command_names();
  auto groups = strings(composition::Names{"driver", "task"});
  auto globals = strings(composition::Names{"--batch", "--backend"});
  for (const auto& global : spec::global_flags) globals.push(text(global.name));
  auto flags = globals;
  for (const auto& option : spec::composed_flags) {
    if (option.role != spec::FlagRole::Backend) flags.push(text("--" + std::string(option.name)));
  }
  auto locals = JsonValue::object();
  auto capabilities = JsonValue::object();
  for (const auto& rule : composition::rules) {
    auto info = describe(rule);
    locals.set(std::string(rule.name), *info.find("flags"));
    capabilities.set(std::string(rule.name), std::move(info));
  }
  out.set("capabilities", std::move(capabilities));
  out.set("commands", commands);
  out.set("groups", groups);
  out.set("flags", flags);
  out.set("aliases", JsonValue::array());
  out.set("flag_migrations", JsonValue::array());
  out.set("type_hints", strings(backends::kVariantTypeNames));
  out.set("--batch", text(batch_help));
  auto contract = JsonValue::object();
  contract.set("commands", commands);
  contract.set("groups", groups);
  contract.set("reachable_groups", groups);
  contract.set("flags", flags);
  contract.set("global_flags", globals);
  model::JsonValue status = model::JsonValue::array();
  status.push(model::JsonValue::string("ok"));
  status.push(model::JsonValue::string("error"));
  contract.set("status_fields", status);
  contract.set("command_paths", commands);
  contract.set("local_flags", locals);
  model::JsonValue envelope_keys = model::JsonValue::array();
  const char* const envelope_names[] = {"schema_version", "ok", "command", "data", "error", "meta", "warnings"};
  for (const char* name : envelope_names) envelope_keys.push(model::JsonValue::string(name));
  contract.set("envelope_keys", envelope_keys);
  contract.set("actions", commands);
  model::JsonValue exit_codes = model::JsonValue::object();
  const char* const code_names[] = {"0", "1", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "-32000", "-32602", "-32601"};
  const double code_values[] = {0, 1, 2, 2, 2, 1, 2, 2, 2, 4, 1, 2, 1, 1, 1, 1, 1, 1, 1};
  for (std::size_t i = 0; i < std::size(code_names); ++i) exit_codes.set(code_names[i], model::JsonValue::number(code_values[i]));
  contract.set("gcp_exit_codes", exit_codes);
  contract.set("envelope_version", model::JsonValue::number(1.0));
  contract.set("ipc_protocol", model::JsonValue::string("gda-ipc-v1"));
  contract.set("ipc_version", model::JsonValue::number(1.0));

  out.set("contract", contract);
  return out;
}

}