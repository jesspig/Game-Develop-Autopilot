#include "spec/composed_tokens.hpp"

#include "backends/backend.hpp"
#include "backends/variant_bridge.hpp"

#include "model/json_parse.hpp"
#include "spec/global_flags.hpp"

namespace gda {
namespace cli {
namespace spec {
namespace {

bool is_ref_dimension(const std::string& name) {
  for (std::size_t i = 0; i < kRefDimensionCount; ++i) {
    if (name == kRefDimensions[i]) return true;
  }
  return false;
}

bool is_member_flag(const std::string& name) {
  return name == "property" || name == "method" || name == "signal" ||
         name == "what" || name == "monitor" || name == "node";
}

bool is_value_flag(const std::string& name) {
  return name == "value" || name == "args" || name == "events" || name == "content";
}

}  // namespace

bool is_composed_option(std::string_view name) {
  const std::string text(name);
  if (is_ref_dimension(text)) return true;
  if (is_member_flag(text)) return true;
  if (is_value_flag(text)) return true;
  return text == "backend" || text == "confirm" || text == "type-hint";
}

ComposedParseResult parse_composed(const std::vector<std::string>& argv) {
  ComposedParseResult result;
  InvocationPlan plan;
  bool verb_seen = false;
  bool only_positionals = false;

  for (std::size_t i = 0; i < argv.size(); ++i) {
    const std::string& token = argv[i];
    if (token == "--") { only_positionals = true; continue; }
    if (only_positionals) { plan.flags.push_back(token); continue; }

    if (!token.empty() && token[0] == '-') {
      const std::size_t eq = token.find('=');
      std::string name = eq == std::string::npos ? token : token.substr(0, eq);
      if (name.size() > 2 && name[0] == '-' && name[1] == '-') name = name.substr(2);
      if (name == "confirm") {
        if (eq == std::string::npos) {
          plan.confirm = true;
          continue;
        }
        std::string lowered = token.substr(eq + 1);
        for (char &ch : lowered) {
          if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        if (lowered == "false" || lowered == "0" || lowered == "no" ||
            lowered == "off") {
          plan.confirm = false;
        } else if (lowered == "true" || lowered == "1" || lowered == "yes" ||
                   lowered == "on" || lowered.empty()) {
          plan.confirm = true;
        } else {
          result.error = "invalid boolean for --confirm: " + lowered;
          return result;
        }
        continue;
      }
      const bool composed_option = is_ref_dimension(name) || is_member_flag(name) ||
                                   is_value_flag(name) || name == "backend" || name == "type-hint";
      if (!composed_option) {
        FlagType flag_type;
        if (global_flag_type("--" + name, flag_type)) {
          if (eq == std::string::npos && flag_type != FlagType::kBoolean && i + 1 < argv.size() &&
              (argv[i + 1].empty() || argv[i + 1][0] != '-')) {
            ++i;
          }
          continue;
        }
        if (token.size() > 2 && token[0] == '-' && token[1] == '-') {
          result.error = "unknown option: --" + name;
          result.suggestion = "run gda --help for the option set";
          return result;
        }
      }
      std::string text;
      if (eq != std::string::npos) text = token.substr(eq + 1);
      else if (i + 1 < argv.size() && (argv[i + 1].empty() || argv[i + 1][0] != '-')) text = argv[++i];

      if (name == "backend") {
        if (text.empty() || backends::find_backend(text) == nullptr) {
          result.error = "unknown backend: " + text;
          result.suggestion = "run gda driver list";
          return result;
        }
        plan.backend = text;
        continue;
      }
      if (name == "type-hint") {
        if (text.empty()) { result.error = "missing value for --type-hint"; return result; }
        if (!backends::is_variant_type(text)) {
          result.error = "unknown variant type: " + text;
          result.suggestion = "run gda commands for supported type hints";
          return result;
        }
        plan.type_hint = text;
        continue;
      }
      if (name == "args") {
        std::string error;
        if (!model::parse_json(text, plan.call_args, error) ||
            !(plan.call_args.is_array() || plan.call_args.is_object())) {
          result.error =
              "invalid JSON for --args: " + (error.empty() ? "expected a JSON array or object" : error);
          return result;
        }
        continue;
      }
      if (is_ref_dimension(name)) {
        if (text.empty()) { result.error = "missing value for --" + name; return result; }
        plan.ref.dimension = name;
        plan.ref.value = text;
        continue;
      }
      if (is_member_flag(name)) {
        if (text.empty()) { result.error = "missing value for --" + name; return result; }
        plan.member.kind = name;
        plan.member.name = text;
        continue;
      }
      if (is_value_flag(name)) {
        std::string error;
        if (!model::parse_json(text, plan.value, error)) {
          result.error = "invalid JSON for --" + name + ": " + error;
          return result;
        }
        continue;
      }

      plan.flags.push_back(token);
      continue;
    }

    if (!verb_seen) {
      if (!parse_verb(token, plan.verb)) {
        result.error = "unknown verb: " + token;
        result.suggestion = "run gda --help for the verb set";
        return result;
      }
      verb_seen = true;
      continue;
    }
    plan.flags.push_back(token);
  }

  if (!verb_seen) {
    result.error = "missing verb";
    result.suggestion = "run gda --help for the verb set";
    return result;
  }
  if (plan.ref.dimension.empty()) {
    result.error = "missing ref dimension";
    result.suggestion = "specify --scene, --resource, --class or another ref dimension";
    return result;
  }
  if (plan.verb == Verb::kCall && plan.ref.dimension == "process" &&
      !plan.call_args.is_null() && !plan.call_args.is_object()) {
    result.error = "invalid JSON for --args: process tool calls require a JSON object";
    result.suggestion = "pass a JSON object with the tool's flat arguments";
    return result;
  }
  const std::string effective_backend = plan.backend.empty() ? std::string(backends::kDefaultBackend) : plan.backend;
  const backends::BackendSpec* backend = backends::find_backend(effective_backend);
  if (backend == nullptr) { result.error = "unknown backend: " + effective_backend; return result; }
  if (!backends::supports(*backend, verb_name(plan.verb), plan.ref.dimension)) {
    result.error = "backend " + effective_backend + " does not support " + verb_name(plan.verb) + " on " + plan.ref.dimension;
    result.suggestion = "run gda driver describe " + effective_backend;
    return result;
  }
  if (!plan.type_hint.empty() && !plan.value.is_null()) {
    std::string text;
    std::string error;
    if (!backends::json_to_variant_text(plan.value, plan.type_hint, text, error)) {
      result.error = error;
      return result;
    }
  }
  result.ok = true;
  result.plan = std::move(plan);
  return result;
}

}  // namespace spec
}  // namespace cli
}  // namespace gda