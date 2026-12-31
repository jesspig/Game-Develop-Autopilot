#include "spec/invocation_plan.hpp"

#include "model/json_parse.hpp"

namespace gda {
namespace cli {
namespace spec {

std::string verb_name(Verb verb) {
  for (const auto& rule : legacy_contract::rules) if (rule.verb == verb) return std::string(rule.name);
  return {};
}

bool parse_verb(const std::string& text, Verb& out) {
  const auto* rule = legacy_contract::find_rule(text);
  if (!rule) return false;
  out = rule->verb;
  return true;
}

bool is_high_risk_verb(Verb verb) {
  for (const auto& rule : legacy_contract::rules) if (rule.verb == verb) return rule.confirm;
  return true;
}

bool requires_confirmation(const InvocationPlan& plan) {
  for (const auto& rule : legacy_contract::rules) {
    if (rule.verb == plan.verb) return rule.requires_confirmation(plan.ref.dimension);
  }
  return true;
}

bool plan_to_json(const InvocationPlan& plan, std::string& out, std::string& error) {
  out.clear();
  error.clear();
  model::JsonValue value = model::JsonValue::object();
  value.set("backend", model::JsonValue::string(plan.backend));
  value.set("verb", model::JsonValue::string(verb_name(plan.verb)));
  model::JsonValue ref = model::JsonValue::object();
  ref.set("dimension", model::JsonValue::string(plan.ref.dimension));
  ref.set("value", model::JsonValue::string(plan.ref.value));
  value.set("ref", ref);
  model::JsonValue member = model::JsonValue::object();
  member.set("kind", model::JsonValue::string(plan.member.kind));
  member.set("name", model::JsonValue::string(plan.member.name));
  value.set("member", member);
  value.set("value", plan.value);
  value.set("call_args", plan.call_args);
  value.set("type_hint", model::JsonValue::string(plan.type_hint));
  value.set("confirm", model::JsonValue::boolean(plan.confirm));
  if (!plan.as.empty()) value.set("as", model::JsonValue::string(plan.as));
  model::JsonValue flags = model::JsonValue::array();
  for (const std::string& flag : plan.flags) flags.push(model::JsonValue::string(flag));
  value.set("flags", flags);
  out = value.dump_compact();
  return true;
}

bool plan_from_json(const std::string& text, InvocationPlan& out, std::string& error) {
  model::JsonValue value;
  if (!model::parse_json(text, value, error)) return false;
  if (!value.is_object()) { error = "plan must be a JSON object"; return false; }
  const model::JsonValue* backend = value.find("backend");
  const model::JsonValue* verb = value.find("verb");
  const model::JsonValue* ref = value.find("ref");
  if (backend == nullptr || !backend->is_string() || verb == nullptr || !verb->is_string() ||
      ref == nullptr || !ref->is_object()) {
    error = "plan requires backend, verb and ref";
    return false;
  }
  InvocationPlan parsed;
  parsed.backend = backend->as_string();
  if (!parse_verb(verb->as_string(), parsed.verb)) {
    error = "unknown verb: " + verb->as_string();
    return false;
  }
  const model::JsonValue* dimension = ref->find("dimension");
  const model::JsonValue* ref_value = ref->find("value");
  if (dimension == nullptr || !dimension->is_string() || ref_value == nullptr || !ref_value->is_string()) {
    error = "ref requires dimension and value";
    return false;
  }
  parsed.ref.dimension = dimension->as_string();
  parsed.ref.value = ref_value->as_string();
  const model::JsonValue* member = value.find("member");
  if (member != nullptr) {
    if (!member->is_object()) { error = "invalid member"; return false; }
    const model::JsonValue* kind = member->find("kind");
    const model::JsonValue* name = member->find("name");
    if (kind != nullptr) {
      if (!kind->is_string()) { error = "invalid member kind"; return false; }
      parsed.member.kind = kind->as_string();
    }
    if (name != nullptr) {
      if (!name->is_string()) { error = "invalid member name"; return false; }
      parsed.member.name = name->as_string();
    }
  }
  const model::JsonValue* payload = value.find("value");
  if (payload != nullptr) parsed.value = *payload;
  const model::JsonValue* call_args = value.find("call_args");
  if (call_args && !call_args->is_null()) {
    if (!call_args->is_array() && !call_args->is_object()) { error = "invalid call_args"; return false; }
    parsed.call_args = *call_args;
  }
  if (const auto* alias = value.find("as")) {
    if (!alias->is_string() || (!alias->as_string().empty() && !legacy_contract::valid_alias(alias->as_string()))) {
      error = "invalid result alias";
      return false;
    }
    parsed.as = alias->as_string();
  }
  const model::JsonValue* hint = value.find("type_hint");
  if (hint != nullptr) {
    if (!hint->is_string()) { error = "invalid type_hint"; return false; }
    parsed.type_hint = hint->as_string();
  }
  const model::JsonValue* confirm = value.find("confirm");
  if (confirm != nullptr) {
    if (!confirm->is_boolean()) { error = "invalid confirm"; return false; }
    parsed.confirm = confirm->as_boolean();
  }
  const model::JsonValue* flags = value.find("flags");
  if (flags != nullptr) {
    if (!flags->is_array()) { error = "invalid flags"; return false; }
    for (const model::JsonValue& item : flags->items()) {
      if (!item.is_string()) { error = "invalid flag entry"; return false; }
      parsed.flags.push_back(item.as_string());
    }
  }
  out = std::move(parsed);
  return true;
}

}  // namespace spec
}  // namespace cli
}  // namespace gda
