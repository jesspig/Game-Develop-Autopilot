#include "backends/backend.hpp"

#include <algorithm>
#include <iterator>

#include "spec/legacy_contract_table.hpp"

namespace gda::cli::backends {
namespace legacy_contract = gda::cli::spec::legacy_contract;

const char* const kBackendNames[] = {"godot"};
const std::size_t kBackendCount = std::size(kBackendNames);
const std::string_view kDefaultBackend = kBackendNames[0];
const std::string_view kBackendEnv = "GDA_BACKEND";

const BackendSpec* find_backend(std::string_view name) {
  static const BackendSpec godot{kDefaultBackend};
  return name == godot.name ? &godot : nullptr;
}

bool supports(const BackendSpec& backend, std::string_view primitive, std::string_view dimension) {
  const auto* rule = legacy_contract::find_rule(primitive);
  return find_backend(backend.name) && rule && rule->accepts_ref(dimension);
}

model::JsonValue describe_json(const BackendSpec& backend) {
  auto out = model::JsonValue::object();
  out.set("name", model::JsonValue::string(std::string(backend.name)));
  auto dimensions = model::JsonValue::array();
  auto capabilities = model::JsonValue::object();
  std::vector<std::string_view> seen;
  for (const auto& rule : legacy_contract::rules) {
    auto refs = model::JsonValue::array();
    for (auto ref : rule.refs) {
      if (!supports(backend, rule.name, ref)) continue;
      refs.push(model::JsonValue::string(std::string(ref)));
      if (std::find(seen.begin(), seen.end(), ref) != seen.end()) continue;
      seen.push_back(ref);
      dimensions.push(model::JsonValue::string(std::string(ref)));
    }
    capabilities.set(std::string(rule.name), std::move(refs));
  }
  out.set("ref_dimensions", std::move(dimensions));
  out.set("capabilities", std::move(capabilities));
  return out;
}

}
