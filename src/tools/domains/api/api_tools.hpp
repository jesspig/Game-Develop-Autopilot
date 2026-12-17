#ifndef GDA_API_TOOLS_HPP
#define GDA_API_TOOLS_HPP

#include <memory>
#include <vector>

#include "tools/base/tool_spec.hpp"
#include "tools/domains/api/api_ops.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot {
namespace api_tools {

inline std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> make_tools() {
  std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> result;
  const std::vector<ParamSpec> params = {
      {"locator", "string", "Object locator: scene:<path relative to the edited root, '.' for the root itself>, singleton:<name>", true},
      {"method", "string", "Method name for api_call", false},
      {"args", "array", "Variant arguments encoded as JSON array", false},
      {"what", "string", "Member list for api_list: properties, methods, signals", false},
      {"type_hint", "string", "Variant type name applied to the last element of 'args' when deserializing it (for example Vector2); ignored by api_list", false},
  };
  result.push_back(make_spec_tool(ToolSpec::builder()
      .name("api_call")
      .desc("Call any method on any locatable Godot object through reflection.")
      .category("Meta")
      .tags({"api", "call", "reflection"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(params)
      .handler(api_ops::handle_call)
      .build()));
  result.push_back(make_spec_tool(ToolSpec::builder()
      .name("api_list")
      .desc("List properties, methods or signals of any locatable Godot object.")
      .category("Meta")
      .tags({"api", "list", "reflection"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(params)
      .handler(api_ops::handle_list)
      .build()));
  return result;
}

} // namespace api_tools
} // namespace game_develop_autopilot

#endif
