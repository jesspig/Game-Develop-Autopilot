#include "app/composed_manifest.hpp"

#include "backends/variant_bridge.hpp"
#include "spec/composed_tokens.hpp"
#include "spec/global_flags.hpp"

namespace gda::cli::app {
namespace {

using model::JsonValue;
using gda::cli::spec::legacy_contract::Rule;
using gda::cli::spec::legacy_contract::Verb;
namespace legacy_contract = gda::cli::spec::legacy_contract;

JsonValue text(std::string_view value) { return JsonValue::string(std::string(value)); }

template <typename Range>
JsonValue strings(const Range& names) {
  auto result = JsonValue::array();
  for (auto name : names) result.push(text(name));
  return result;
}

std::string_view operation_help(Verb verb) {
  switch (verb) {
    case Verb::kGet: return "Read a property or object, or collect a game response by request ID.";
    case Verb::kSet: return "Assign a JSON value to a property and return the result.";
    case Verb::kList: return "Discover members, signatures, constants or classes without invoking them.";
    case Verb::kCall: return "Invoke a method with positional arguments and return its result.";
    case Verb::kSignal: return "Emit a signal with optional positional arguments.";
    case Verb::kTree: return "Inspect the selected scene subtree with optional depth and node limits.";
    case Verb::kResource: return "Load a project resource and inspect its metadata.";
    case Verb::kFile: return "Read or write a UTF-8 project file.";
    case Verb::kExec: return "Run trusted script code in the editor or send a request to a game session.";
    case Verb::kTxn: return "Inspect, undo or redo the edited scene history.";
    case Verb::kWatch: return "Take a single snapshot of node and scene state.";
    case Verb::kCreate: return "Instantiate a node and attach it to the edited scene.";
    case Verb::kDelete: return "Remove a non-root node from the edited scene.";
    case Verb::kSave: return "Save the edited scene to its current path or a new project path.";
  }
  return {};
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
      details.set("local_ops", strings(legacy_contract::local_debug_operations));
      details.set("game_ops", strings(legacy_contract::runtime_operations));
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
    if (rule.verb == Verb::kList) details.set("what", strings(legacy_contract::managed_kinds));
    if (rule.verb == Verb::kCall) details.set("max_args", JsonValue::number(legacy_contract::managed_arg_limit));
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
  if (rule.args != legacy_contract::Args::None) {
    out.set("args", text(rule.args == legacy_contract::Args::Object ? "object" : "array"));
    out.set("args_required", JsonValue::boolean(rule.args_required));
    out.set("args_help", text(args_help(rule.verb)));
  }
  if (rule.accepts_member("what")) out.set("what", strings(legacy_contract::list_kinds));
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

constexpr std::pair<std::string_view, std::string_view> management[] = {
    {"task get", "ID [--wait SECONDS]  Fetch a submitted program without running it again."},
    {"driver list", "List available backends."},
    {"driver describe", "[BACKEND]  Show valid verb and locator combinations."},
    {"driver status", "Show the default backend."},
    {"driver use", "BACKEND  Set the default backend."},
    {"commands", "Print the complete machine-readable grammar."},
    {"test", "init|discover|run|inventory-check|export-check|self-test  User project GDScript/C# unit test framework."},
    {"log tail", "[--source editor|debugger|plugin|cli|all] [--cursor CURSOR] [--limit N] [--since TS] [--type NAME] [--severity NAME] [--request-id ID]  Tail unified GDA logs incrementally."},
    {"log status", "[--source editor|debugger|plugin|cli|all]  Show persisted log segments, rotation limits, correlation links and read-time desensitization."},
    {"log stream", "[--source editor|debugger|plugin|cli|all] [--severity error|warning|all] [--duration SECONDS] [--max-events N]  Subscribe to live GDA log pushes over loopback IPC."},
};

JsonValue command_names() {
  auto commands = JsonValue::array();
  for (const auto& entry : management) commands.push(text(entry.first));
  for (const auto& rule : legacy_contract::rules) commands.push(text(rule.name));
  return commands;
}

bool known_dimension(std::string_view name) {
  for (const auto& rule : legacy_contract::rules) {
    for (auto ref : rule.refs) if (ref == name) return true;
  }
  return false;
}

void push_unique(JsonValue& array, const JsonValue& item) {
  for (const JsonValue& existing : array.items()) if (existing.as_string() == item.as_string()) return;
  array.push(item);
}

}

bool usage_accepts_argument(std::string_view usage) {
  const auto start = usage.find_first_not_of(" \t");
  if (start == std::string_view::npos) return false;
  const auto stop = usage.find_first_of(" \t", start);
  const auto token = usage.substr(start, stop == std::string_view::npos ? stop : stop - start);
  if (token.empty()) return false;
  if (token.front() == '[' || token.find('|') != std::string_view::npos) return true;
  for (char ch : token) if (!(ch >= 'A' && ch <= 'Z')) return false;
  return true;
}

bool composed_help(const std::vector<std::string>& args, JsonValue& out, std::string& error) {
  error.clear();
  out = JsonValue::object();
  const Rule* rule = nullptr;
  const spec::ComposedFlag* focus = nullptr;
  const spec::GlobalFlag* global = nullptr;
  std::vector<const spec::ComposedFlag*> selected;
  std::vector<std::string> words;
  std::string_view ref;
  std::string_view member;
  bool batch = false;
  bool confirmed = false;
  auto missing = JsonValue::array();
  bool backend_seen = false;
  auto fail = [&](std::string message) { error = std::move(message); return false; };
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto& token = args[i];
    if (token == "--help") continue;
    if (token.rfind("--", 0) != 0) {
      words.push_back(token);
      global = nullptr;
      if (focus && focus->role == spec::FlagRole::Backend) focus = nullptr;
      continue;
    }
    const auto eq = token.find('=');
    const auto key = token.substr(0, eq);
    if (key == "--batch") { batch = true; global = nullptr; continue; }
    if ((key == "--verb" || key == "--dimension") && !words.empty() && words.front() == "commands") {
      if (eq == std::string::npos && i + 1 < args.size()) ++i;
      continue;
    }
    const spec::ComposedFlag* option = nullptr;
    for (const auto& candidate : spec::composed_flags) {
      if (candidate.name == key.substr(2)) option = &candidate;
    }
    const spec::GlobalFlag* common = nullptr;
    for (const auto& candidate : spec::global_flags) if (candidate.name == key) common = &candidate;
    if (!option && !common) return fail("unknown option: " + key);
    const bool boolean = common ? common->type == spec::FlagType::kBoolean : option->role == spec::FlagRole::Confirm;
    const bool needs_value = !boolean && eq == std::string::npos;
    const bool absent = needs_value && (i + 1 == args.size() || args[i + 1].rfind("--", 0) == 0);
    if (needs_value && !absent) ++i;
    if (absent || (eq != std::string::npos && eq + 1 == token.size() && !boolean)) missing.push(text(key + " <value>"));
    if (common || option->role == spec::FlagRole::Backend) {
      if (common && (key != "--pretty" || args.size() == 2)) global = common;
      if (!common) { backend_seen = true; focus = option; global = nullptr; }
      continue;
    }
    global = nullptr;
    focus = option;

    for (const auto* used : selected) {
      if (used->role == option->role) return fail("conflicting options: --" + std::string(used->name) + " and " + key);
    }
    selected.push_back(option);
    if (option->role == spec::FlagRole::Ref) ref = option->name;
    if (option->role == spec::FlagRole::Member) member = option->name;
    if (option->role == spec::FlagRole::Confirm) {
      confirmed = eq == std::string::npos;
      if (!confirmed && !spec::read_confirm(token.substr(eq + 1), confirmed)) return fail("invalid boolean for --confirm");
    }
  }
  if (batch) {
    if (!words.empty() || !selected.empty()) return fail("batch steps belong on stdin");
    out.set("flag", text("--batch"));
    out.set("description", text(batch_help));
    out.set("example", text(R"(["get","--scene",".","--property","name"])"));
    return true;
  }
  if (!words.empty()) {
    const auto& topic = words.front();
    if (topic == "task" || topic == "driver" || topic == "commands" || topic == "log") {
      if (!selected.empty()) return fail("unexpected option for " + topic);
      const std::string sub = words.size() > 1 ? words[1] : "";
      auto usage = JsonValue::array();
      bool accepts_argument = false;
      for (const auto& entry : management) {
        const auto path = entry.first;
        if (path == topic + " " + sub || (sub.empty() && path.substr(0, path.find(' ')) == topic)) {
          usage.push(text("gda " + std::string(path) + " " + std::string(entry.second)));
          if (usage_accepts_argument(entry.second)) accepts_argument = true;
        }
      }
      if (words.size() > 3 || (words.size() == 3 && !accepts_argument) || !usage.size())
        return fail("unknown help topic");
      out.set("usage", std::move(usage));
      if (topic == "commands") {
        out.set("filters", text("Optional --verb NAME and --dimension NAME narrow the returned surface."));
      }
      if (!global) return true;
    } else {
      rule = legacy_contract::find_rule(topic);
      if (!rule) return fail("unknown verb: " + topic);
      if (words.size() != 1) return fail("unexpected argument: " + words[1]);
    }
  }
  if (rule) {
    using Role = spec::FlagRole;
    auto available = [&](const spec::ComposedFlag& flag) {
      return flag.accepts(*rule) && !(flag.role == Role::Member && ref == "runtime");
    };
    for (const auto* flag : selected) {
      if (!available(*flag)) return fail("unsupported option for " + std::string(rule->name) + ": --" + std::string(flag->name));
    }
    if (!focus && !global) out = describe(*rule);
    out.set("verb", text(rule->name));
    out.set("operation", text(operation_help(rule->verb)));
    auto next = JsonValue::array();
    auto required = std::move(missing);
    auto seen = [&](Role role) {
      for (auto* flag : selected) if (flag->role == role) return true;
      return false;
    };
    if (ref.empty()) required.push(text("<locator>"));
    else {
      out.set("locator", text(ref));
      auto info = locator_details(*rule, ref);
      for (const auto& item : info.members()) out.set(item.first, item.second);
    }
    if (!member.empty()) out.set("member", text(member));
    if (member.empty() && !rule->valid_member(ref, {}, {}) && rule->members.size())
      required.push(text("--" + std::string(*rule->members.begin())));
    if (rule->value_required && !seen(Role::Value)) required.push(text("--value"));
    if (rule->args_required && !seen(Role::Args)) required.push(text("--args"));
    const bool confirm = rule->requires_confirmation(ref);
    if (confirm && !confirmed) required.push(text("--confirm"));
    for (const auto& flag : spec::composed_flags) {
      if (flag.role == Role::Backend && backend_seen) continue;
      if (!available(flag) || seen(flag.role) || (flag.role == Role::Confirm && !confirm && !ref.empty())) continue;
      next.push(text("--" + std::string(flag.name)));
    }
    out.set("remaining_required", std::move(required));
    out.set("next_flags", std::move(next));
    std::string usage = "gda " + std::string(rule->name) + " --" + (ref.empty() ? "<locator>" : std::string(ref)) + " TARGET";
    if (!member.empty()) usage += " --" + std::string(member) + " NAME";
    else if (!rule->valid_member(ref, {}, {}) && rule->members.size()) usage += " --" + std::string(*rule->members.begin()) + " NAME";
    if (rule->value_required) usage += " --value JSON";
    if (rule->args_required) usage += " --args JSON";
    if (confirm) usage += " --confirm";
    if (!out.find("usage")) out.set("usage", text(usage + " [options]"));
  }
  if (global) {
    out.set("flag", text(global->name));
    out.set("description", text(global->description));
    out.set("type", text(global->type == spec::FlagType::kBoolean ? "boolean" : "string"));
    return true;
  }
  if (!focus) {
    if (!rule) {
      out.set("usage", text("gda <verb> --<locator> TARGET [options]"));
      out.set("commands", command_names());
      out.set("help", text("Append --help at any point: gda get --help | gda get --scene . --help | gda get --scene . --property --help"));
      out.set("--batch", text(batch_help));
    }
    return true;
  }
  const auto flag = "--" + std::string(focus->name);
  out.set("flag", text(flag));
  const auto& option = *focus;
  out.set("description", text(option.description));
  if (flag == "--args-file") {
    out.set("stdin", text("-"));
    out.set("batch_stdin", JsonValue::boolean(false));
  }
  if (flag == "--type-hint") out.set("choices", strings(backends::kVariantTypeNames));
  if (flag == "--what") out.set("choices", strings(ref == "managed" ? legacy_contract::managed_kinds : legacy_contract::list_kinds));
  if (!rule) {
    auto verbs = JsonValue::array();
    for (const auto& candidate : legacy_contract::rules) if (option.accepts(candidate)) verbs.push(text(candidate.name));
    out.set("verbs", std::move(verbs));
  } else if (option.role == spec::FlagRole::Args) {
    out.set("args", text(rule->args == legacy_contract::Args::Array ? "array" : "object"));
    out.set("required", JsonValue::boolean(rule->args_required));
    out.set("args_help", text(args_help(rule->verb)));
  } else if (option.role == spec::FlagRole::Confirm) {
    out.set("confirm_refs", *describe(*rule).find("confirm_refs"));
  }
  return true;
}

JsonValue composed_manifest() {
  auto out = JsonValue::object();
  out.set("schema_version", JsonValue::number(1.0));
  out.set("surface", text("composed"));
  auto commands = command_names();
  auto groups = strings(legacy_contract::Names{"driver", "task"});
  auto globals = strings(legacy_contract::Names{"--batch", "--backend"});
  for (const auto& global : spec::global_flags) globals.push(text(global.name));
  auto flags = globals;
  flags.push(text("--verb"));
  flags.push(text("--dimension"));
  for (const auto& option : spec::composed_flags) {
    if (option.role != spec::FlagRole::Backend) flags.push(text("--" + std::string(option.name)));
  }
  auto locals = JsonValue::object();
  auto capabilities = JsonValue::object();
  for (const auto& rule : legacy_contract::rules) {
    auto info = describe(rule);
    locals.set(std::string(rule.name), *info.find("flags"));
    capabilities.set(std::string(rule.name), std::move(info));
  }
  locals.set("commands", strings(legacy_contract::Names{"--verb", "--dimension"}));
  out.set("capabilities", std::move(capabilities));
  out.set("commands", commands);
  out.set("groups", groups);
  out.set("flags", flags);
  out.set("aliases", JsonValue::array());
  out.set("flag_migrations", JsonValue::array());
  out.set("type_hints", strings(backends::kVariantTypeNames));
  out.set("--batch", text(batch_help));
  auto args_file = JsonValue::object();
  args_file.set("flag", text("--args-file"));
  args_file.set("stdin", text("-"));
  args_file.set("batch_stdin", JsonValue::boolean(false));
  out.set("args_file", args_file);
  auto contract = JsonValue::object();
  contract.set("commands", commands);
  contract.set("groups", groups);
  contract.set("reachable_groups", groups);
  contract.set("flags", flags);
  contract.set("global_flags", globals);
  contract.set("args_file", args_file);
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
  const char* const code_names[] = {"0", "1", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24", "-32000", "-32602", "-32601"};
  const double code_values[] = {0, 1, 2, 2, 2, 1, 2, 2, 2, 4, 1, 2, 1, 1, 1, 1, 2, 3, 3, 3, 2, 1, 1, 1};
  for (std::size_t i = 0; i < std::size(code_names); ++i) exit_codes.set(code_names[i], model::JsonValue::number(code_values[i]));
  contract.set("gcp_exit_codes", exit_codes);
  model::JsonValue exit_semantics = model::JsonValue::object();
  exit_semantics.set("success", model::JsonValue::number(0));
  exit_semantics.set("tool_failure", model::JsonValue::number(1));
  exit_semantics.set("transport_failure", model::JsonValue::number(2));
  exit_semantics.set("usage_error", model::JsonValue::number(3));
  exit_semantics.set("confirmation_required", model::JsonValue::number(4));
  exit_semantics.set("interrupted", model::JsonValue::number(130));
  contract.set("exit_codes", exit_semantics);
  contract.set("envelope_version", model::JsonValue::number(1.0));
  contract.set("ipc_protocol", model::JsonValue::string("gda-ipc-v1"));
  contract.set("ipc_version", model::JsonValue::number(1.0));

  out.set("contract", contract);
  return out;
}

bool composed_manifest_filter(const std::string& verb, const std::string& dimension, JsonValue& out,
                              std::string& error) {
  error.clear();
  if (verb.empty() && dimension.empty()) {
    out = composed_manifest();
    return true;
  }
  const Rule* selected = nullptr;
  if (!verb.empty()) {
    selected = legacy_contract::find_rule(verb);
    if (selected == nullptr) {
      error = "unknown verb: " + verb;
      return false;
    }
  }
  if (!dimension.empty() && !known_dimension(dimension)) {
    error = "unknown dimension: " + dimension;
    return false;
  }
  out = JsonValue::object();
  out.set("schema_version", JsonValue::number(1.0));
  out.set("surface", text("composed"));
  auto filter = JsonValue::object();
  if (!verb.empty()) filter.set("verb", text(verb));
  if (!dimension.empty()) filter.set("dimension", text(dimension));
  out.set("filter", std::move(filter));
  auto commands = JsonValue::array();
  auto capabilities = JsonValue::object();
  auto local = JsonValue::array();
  for (const auto& rule : legacy_contract::rules) {
    if (selected != nullptr && &rule != selected) continue;
    if (!dimension.empty() && !rule.accepts_ref(dimension)) continue;
    commands.push(text(rule.name));
    JsonValue info = describe(rule);
    if (!dimension.empty()) {
      auto refs = JsonValue::array();
      refs.push(text(dimension));
      info.set("ref_dimensions", std::move(refs));
      const bool confirm = rule.requires_confirmation(dimension);
      info.set("confirm", JsonValue::boolean(confirm));
      auto confirm_refs = JsonValue::array();
      if (confirm) confirm_refs.push(text(dimension));
      info.set("confirm_refs", std::move(confirm_refs));
      const auto* overrides = info.find("locator_overrides");
      const auto* selected_override = overrides == nullptr ? nullptr : overrides->find(dimension);
      if (selected_override == nullptr) info.erase("locator_overrides");
      else {
        auto pruned = JsonValue::object();
        pruned.set(dimension, *selected_override);
        info.set("locator_overrides", std::move(pruned));
      }
    }
    for (const JsonValue& flag : info.find("flags")->items()) push_unique(local, flag);
    capabilities.set(std::string(rule.name), std::move(info));
  }
  auto globals = strings(legacy_contract::Names{"--batch", "--backend"});
  for (const auto& global : spec::global_flags) globals.push(text(global.name));
  auto flags = globals;
  for (const JsonValue& flag : local.items()) push_unique(flags, flag);
  out.set("commands", std::move(commands));
  out.set("capabilities", std::move(capabilities));
  out.set("global_flags", std::move(globals));
  out.set("flags", std::move(flags));
  return true;
}

}