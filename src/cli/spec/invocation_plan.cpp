#include "spec/invocation_plan.hpp"

#include <algorithm>

namespace gda {
namespace cli {
namespace spec {

std::string verb_name(Verb verb) {
  const int index = static_cast<int>(verb);
  if (index < 0 || index >= static_cast<int>(kVerbCount)) return std::string();
  return kVerbNames[index];
}

bool parse_verb(const std::string& text, Verb& out) {
  for (std::size_t i = 0; i < kVerbCount; ++i) {
    if (text != kVerbNames[i]) continue;
    out = static_cast<Verb>(static_cast<int>(i));
    return true;
  }
  return false;
}

bool plan_to_json(const InvocationPlan& plan, std::string& out, std::string& error) {
  out.clear();
  error.clear();
  model::JsonValue value = model::JsonValue::object();
  value.set("backend", model::JsonValue::string(plan.backend));
  value.set("verb", model::JsonValue::string(verb_name(plan.verb)));
  value.set("ref", model::JsonValue::string(plan.ref.dimension + ":" + plan.ref.value));
  out = value.dump_compact();
  return true;
}

}  // namespace spec
}  // namespace cli
}  // namespace gda
