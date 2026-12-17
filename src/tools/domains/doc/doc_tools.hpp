#ifndef GDA_DOC_TOOLS_HPP
#define GDA_DOC_TOOLS_HPP

#include "util/json_value.hpp"
#include <memory>
#include <string>
#include <vector>

#include "tools/domains/doc/doc_ops.hpp"
#include <tools/base/tool_spec.hpp>

namespace game_develop_autopilot {
namespace doc_tools {

namespace {

const std::vector<ParamSpec> kGetDocsClassParams = {
    {"class", "string", "Godot class name (e.g. 'Node2D', 'TileMap') or builtin Variant type name (e.g. 'Vector2', 'Color', 'Rect2', 'StringName'); builtin types return value_kind/variant_type/json_shape plus a curated methods/constants subset. Required unless query is given; class and query are mutually exclusive", false},
    {"query", "string", "Search mode: when set, class is not read and the name is matched case-insensitively as a substring against every registered class name (e.g. 'node' matches Node, Node2D, SceneTree); returns up to 50 matches with name, parent and api_type instead of one class signature", false},
    {"section", "string", "Optional comma-separated subset of sections to return: methods, properties, signals, enums, constants (default: all). Use it to shrink huge classes", false},
    {"member", "string", "Optional member name filter within the returned sections; case-insensitive substring by default, or exact case-sensitive match when 'exact' is true (default: empty = no filter)", false},
    {"exact", "boolean", "When true, 'member' must match the member name exactly; when false (default) it is a case-insensitive substring filter", false},
};

} // namespace

inline std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> make_tools() {
  std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> v;
  v.reserve(1);
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("get_docs_class")
      .desc("Get a Godot class's reflected signature info from ClassDB (no docstrings, unlike the official documentation), or search class names when query is given. Two modes: (1) class mode (default) requires class and returns parent_class, api_type, can_instantiate, methods, properties, signals, enums and constants; builtin Variant type names (Vector2, Color, Rect2, StringName and the rest of the Variant codec coverage) are accepted too and return value_kind/variant_type/json_shape with a curated methods/constants subset; errors when the class does not exist. Optional section (comma-separated methods/properties/signals/enums/constants), member (case-insensitive substring by default) and exact (case-sensitive exact member match) narrow the output for huge classes. (2) query mode requires query, ignores class and returns up to 50 classes whose names contain the query case-insensitively, each with name, parent and api_type — use it first to confirm an exact class name, then call again with class. class and query are mutually exclusive. Example: {\"query\": \"node\"} or {\"class\": \"Node2D\", \"section\": \"methods\", \"member\": \"position\"}.")
      .category("Docs")
      .tags({"docs", "class", "get", "search"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(kGetDocsClassParams)
      .handler(doc_ops::handle_get_class)
      .build()));
  return v;
}

} // namespace doc_tools
} // namespace game_develop_autopilot

#endif
