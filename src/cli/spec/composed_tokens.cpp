#include "spec/composed_tokens.hpp"

#include "backends/backend.hpp"
#include "backends/variant_bridge.hpp"
#include "model/json_parse.hpp"
#include "spec/global_flags.hpp"
#include "spec/parse_options.hpp"

namespace gda::cli::spec {
namespace {

const ComposedFlag* find_flag(std::string_view name) {
  for (const auto& flag : composed_flags) if (flag.name == name) return &flag;
  return nullptr;
}

bool result_reference(const model::JsonValue& value) {
  const auto* name = value.find("$ref");
  return name && value.size() == 1 && name->is_string() && legacy_contract::valid_alias(name->as_string());
}

}

bool read_confirm(std::string text, bool& confirm) {
  for (char& ch : text) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
  if (legacy_contract::contains({"yes", "true", "1", "on"}, text)) confirm = true;
  else if (legacy_contract::contains({"no", "false", "0", "off"}, text)) confirm = false;
  else return false;
  return true;
}

bool ComposedFlag::accepts(const legacy_contract::Rule& rule) const {
  switch (role) {
    case FlagRole::Ref: return rule.accepts_ref(name);
    case FlagRole::Member: return rule.accepts_member(name);
    case FlagRole::Value:
    case FlagRole::Hint: return rule.value_required;
    case FlagRole::Args: return rule.args != legacy_contract::Args::None;
    default: return true;
  }
}

bool is_composed_option(std::string_view name) { return find_flag(name) != nullptr; }

ComposedParseResult parse_composed(const std::vector<std::string>& argv) {
  InvocationPlan plan;
  const legacy_contract::Rule* rule = nullptr;
  std::vector<const ComposedFlag*> seen;
  std::vector<std::string> globals;
  bool has_value = false;
  auto fail = [&](std::string error) {
    return ComposedParseResult{false, std::move(error), rule ? "run gda " + std::string(rule->name) + " --help" : "run gda --help", {}};
  };
  for (std::size_t i = 0; i < argv.size(); ++i) {
    const auto& token = argv[i];
    if (token.empty() || token.front() != '-') {
      if (rule) return fail("unexpected argument: " + token);
      rule = legacy_contract::find_rule(token);
      if (!rule) return fail("unknown verb: " + token);
      plan.verb = rule->verb;
      continue;
    }
    const auto eq = token.find('=');
    const auto key = token.substr(0, eq);
    const auto* flag = key.rfind("--", 0) == 0 ? find_flag(key.substr(2)) : nullptr;
    if (!flag) {
      FlagType type;
      if (!global_flag_type(key, type)) return fail("unknown option: " + key);
      globals.push_back(token);
      if (type != FlagType::kBoolean && eq == std::string::npos) {
        if (i + 1 == argv.size() || argv[i + 1].rfind("-", 0) == 0) return fail("missing value for " + key);
        globals.push_back(argv[++i]);
      }
      continue;
    }
    for (const auto* previous : seen) {
      if (previous->role == flag->role) return fail("conflicting options: --" + std::string(previous->name) + " and " + key);
    }
    seen.push_back(flag);
    if (flag->role == FlagRole::Confirm) {
      if (eq == std::string::npos) plan.confirm = true;
      else if (!read_confirm(token.substr(eq + 1), plan.confirm)) return fail("invalid boolean for --confirm");
      continue;
    }
    std::string text;
    if (eq != std::string::npos) text = token.substr(eq + 1);
    else if (i + 1 < argv.size() && (argv[i + 1].rfind("-", 0) != 0 || flag->role == FlagRole::Value)) text = argv[++i];
    if (text.empty()) return fail("missing value for " + key);
    std::string error;
    switch (flag->role) {
      case FlagRole::Backend:
        if (!backends::find_backend(text)) return fail("unknown backend: " + text);
        plan.backend = text;
        break;
      case FlagRole::Ref:
        if (key == "--memory" && !legacy_contract::valid_alias(text)) return fail("invalid --memory name");
        plan.ref = {std::string(flag->name), text};
        break;
      case FlagRole::Member:
        if (key == "--what" && !legacy_contract::valid_what(text)) return fail("unknown --what category: " + text);
        plan.member = {std::string(flag->name), text};
        break;
      case FlagRole::Alias:
        if (!legacy_contract::valid_alias(text)) return fail("invalid --as name");
        plan.as = text;
        break;
      case FlagRole::Hint:
        if (!backends::is_variant_type(text)) return fail("unknown variant type: " + text);
        plan.type_hint = text;
        break;
      case FlagRole::Value:
        if (!model::parse_json(text, plan.value, error)) return fail("invalid JSON for --value: " + error);
        has_value = true;
        break;
      case FlagRole::Args:
        if (key == "--args-file") return fail("expand --args-file before parsing the plan");
        if (!model::parse_json(text, plan.call_args, error)) return fail("invalid JSON for --args: " + error);
        if (!plan.call_args.is_array() && !plan.call_args.is_object()) return fail("--args requires an array or object");
        break;
      case FlagRole::Confirm: break;
    }
  }
  if (!rule) return fail("missing verb");
  if (!globals.empty()) {
    OptionsView options;
    ParseFailure failure;
    if (!parse_global_options(globals, options, failure)) return fail(failure.message);
  }
  for (const auto* flag : seen) {
    if (!flag->accepts(*rule)) return fail("unsupported option for " + std::string(rule->name) + ": --" + std::string(flag->name));
  }
  if (plan.ref.dimension.empty()) return fail("missing ref dimension");
  if (!rule->valid_target(plan.ref.dimension, plan.ref.value)) return fail("invalid --" + plan.ref.dimension);
  if (!rule->valid_member(plan.ref.dimension, plan.member.kind, plan.member.name)) {
    if (plan.member.kind.empty()) return fail("missing --" + std::string(*rule->members.begin()));
    return fail("invalid --" + plan.member.kind + " for --" + plan.ref.dimension);
  }
  if (rule->value_required && !has_value) return fail("missing --value");
  if (rule->args_required && plan.call_args.is_null()) return fail("missing --args");
  if (!plan.call_args.is_null() && !result_reference(plan.call_args)) {
    if (rule->args == legacy_contract::Args::Array && !plan.call_args.is_array()) return fail("--args requires a JSON array");
    if (!rule->valid_arg_count(plan.ref.dimension, plan.call_args.size())) return fail("too many --args for --" + plan.ref.dimension);
    if (rule->args == legacy_contract::Args::Object && !plan.call_args.is_object()) return fail("--args requires a JSON object");
  }
  if (!plan.type_hint.empty() && !result_reference(plan.value)) {
    std::string text, error;
    if (!backends::json_to_variant_text(plan.value, plan.type_hint, text, error)) return fail(error);
  }
  return {true, {}, {}, std::move(plan)};
}

}