#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace game_develop_autopilot::runtime::game_bridge {

struct ValidateElementBase {
  std::string path;
  uint64_t instance_id = 0;
};

template <typename Node, typename LookupByPath, typename LookupById>
inline Node *resolve_validate_node(const ValidateElementBase &element,
                                  LookupByPath &&, LookupById &&lookup_by_id) {
  if (element.instance_id == 0) return nullptr;
  return lookup_by_id(element.instance_id);
}

} // namespace game_develop_autopilot::runtime::game_bridge
