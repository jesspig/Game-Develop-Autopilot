#ifndef GDA_THEME_TOOLS_HPP
#define GDA_THEME_TOOLS_HPP

#include "util/json_value.hpp"
#include <memory>
#include <string>
#include <vector>

#include "tools/domains/theme/theme_ops.hpp"
#include <tools/base/tool_spec.hpp>

namespace game_develop_autopilot {
namespace theme_tools {

namespace {

const std::vector<ParamSpec> kGetThemeInfoParams = {
    {"path", "string", "Path of a saved .tres theme file to inspect", true},
};

const std::vector<ParamSpec> kUpdateThemeParams = {
    {"path", "string", "Destination or existing .tres theme path inside res:// (res:// only, user:// rejected), e.g. 'res://themes/main.tres'", true},
    {"base_type", "string", "Only with action=create: base type stored as resource metadata for reference, e.g. 'Control'; Godot themes carry no global base type", false},
    {"colors", "object", "Only with action=bundle: color items as object mapping theme_type to {varname: color} objects, e.g. {'Button': {'font_color': '#ff0000'}}; each color accepts a hex string like '#rrggbb' or '#rrggbbaa' or an object {r,g,b,a} with floats in 0..1", false},
    {"constants", "object", "Only with action=bundle: constant items as object mapping theme_type to {varname: integer} objects, e.g. {'Button': {'separation': 4}}", false},
    {"font_sizes", "object", "Only with action=bundle: font size items as object mapping theme_type to {varname: integer} objects, e.g. {'Label': {'font_size': 16}}", false},
    {"styleboxes", "object", "Only with action=bundle: stylebox items as object mapping theme_type to {varname: stylebox} objects, e.g. {'Button': {'normal': {'bg_color': '#202020'}}}; each stylebox holds optional bg_color and border_color (hex string or {r,g,b,a}), border_width {left,top,right,bottom}, corner_radius {top_left,top_right,bottom_right,bottom_left} and content_margin {left,top,right,bottom} — every field is optional, and border_width/content_margin also accept a single number applied to all sides", false},
};

const std::vector<ParamSpec> kUpdateControlLayoutParams = {
    {"theme_path", "string", "Only with action=apply: path of the .tres theme file to assign", false},
    {"control_path", "string", "Only with action=apply: path of the Control node in the edited scene receiving the theme; only the in-memory scene changes — call save_editor_scene afterwards to persist", false},
    {"path", "string", "Only with action=layout: path of the Control node in the edited scene; only the in-memory scene changes — call save_editor_scene to persist", false},
    {"preset", "integer", "Only with action=layout: Control LayoutPreset integer 0..15, same numbering as set_control_anchor_preset: top_left=0, top_right=1, bottom_left=2, bottom_right=3, center_left=4, center_top=5, center_right=6, center_bottom=7, center=8, left_wide=9, top_wide=10, right_wide=11, bottom_wide=12, vcenter_wide=13, hcenter_wide=14, full_rect=15; mutually exclusive with anchors", false},
    {"keep_offsets", "boolean", "Only with action=layout: keep current offsets when applying preset (boolean, default false); only used with preset", false},
    {"anchors", "object", "Only with action=layout: anchor overrides as object with optional left, top, right, bottom floats; mutually exclusive with preset; partial objects apply only the given sides", false},
    {"offsets", "object", "Only with action=layout: offset overrides as object with optional left, top, right, bottom numbers in pixels; applied after preset and anchors; partial objects apply only the given sides", false},
    {"size_flags_h", "integer", "Only with action=layout: horizontal size flags integer to assign", false},
    {"size_flags_v", "integer", "Only with action=layout: vertical size flags integer to assign", false},
    {"grow_h", "integer", "Only with action=layout: horizontal grow direction integer to assign", false},
    {"grow_v", "integer", "Only with action=layout: vertical grow direction integer to assign", false},
    {"min_size", "object", "Only with action=layout: custom minimum size as object with optional x, y numbers; partial objects keep the other axis", false},
};

const std::vector<std::string> kUpdateThemeActions = {"create", "bundle"};
const std::vector<std::string> kUpdateControlLayoutActions = {"apply", "layout"};

} // namespace

inline std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> make_tools() {
  std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> v;
  v.reserve(3);
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("get_theme_info")
      .desc("Inspect a saved .tres theme: lists every theme type it defines and the item names registered under each type, grouped into colors, constants, font_sizes and styleboxes. Use it before update_theme action=bundle to discover valid theme_type/varname pairs. Requires path. Returns path, type_count and the types array.")
      .category("Theme")
      .tags({"theme", "inspect"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(kGetThemeInfoParams)
      .handler(theme_ops::handle_get_theme_info)
      .build()));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("update_theme")
      .desc("Create or update a Theme resource on disk (WritesFile, no confirmation). action selects the operation: 'create' writes a new empty Theme at path (res:// .tres only; user:// rejected; missing directories are created and an existing file is never overwritten) and optionally stores base_type as resource metadata; 'bundle' loads the theme at path, applies every requested item from colors, constants, font_sizes and styleboxes (mapping theme_type to {varname: value}), then saves back once with a reload verification. Colors accept hex strings like \"#rrggbb\" or \"#rrggbbaa\" or objects {r,g,b,a} with floats in 0..1; constants and font_sizes take integers; styleboxes take StyleBoxFlat definitions with the same fields as the former set_theme_stylebox_flat. Use get_theme_info to discover valid type and name pairs. Example: {\"action\": \"create\", \"path\": \"res://themes/main.tres\"} or {\"action\": \"bundle\", \"path\": \"res://themes/main.tres\", \"colors\": {\"Button\": {\"font_color\": \"#ff0000\"}}}.")
      .category("Theme")
      .tags({"theme", "create", "bundle", "color", "constant", "font_size", "stylebox"})
      .side_effect(SideEffect::WritesFile)
      .flags(tool_flags::kNone)
      .params(kUpdateThemeParams)
      .handler(theme_ops::handle_update_theme)
      .raw_schema(schema::build_action_schema(
          kUpdateThemeActions, kUpdateThemeParams,
          "create: write a new empty theme resource at path; bundle: apply colors, constants, font_sizes and styleboxes to an existing theme and save once"))
      .examples({"update_theme action=create path=res://themes/main.tres",
       "update_theme action=bundle path=res://themes/main.tres colors={\"Button\":{\"font_color\":\"#ff0000\"}}"})
      .build()));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("update_control_layout")
      .desc("Change a Control node in the edited scene in one undo step (WritesScene, no confirmation). action selects the operation: 'apply' requires theme_path and control_path and assigns that .tres theme to the Control — only the in-memory scene changes, call save_editor_scene afterwards; 'layout' requires path (the Control node) and applies an optional preset (LayoutPreset integer 0..15) first, then anchors, offsets, size flags, grow directions and custom minimum size in fixed order — preset and anchors are mutually exclusive, and only the in-memory scene changes, call save_editor_scene to persist. Example: {\"action\": \"apply\", \"theme_path\": \"res://themes/main.tres\", \"control_path\": \"UI/Panel\"} or {\"action\": \"layout\", \"path\": \"UI/Panel\", \"preset\": 8}.")
      .category("Theme")
      .tags({"control", "layout", "anchor", "theme", "apply"})
      .side_effect(SideEffect::WritesScene)
      .flags(tool_flags::kSceneTarget)
      .params(kUpdateControlLayoutParams)
      .handler(theme_ops::handle_update_control_layout)
      .raw_schema(schema::build_action_schema(
          kUpdateControlLayoutActions, kUpdateControlLayoutParams,
          "apply: assign a .tres theme to a Control node; layout: apply preset, anchors, offsets, size flags, grow and minimum size to a Control node"))
      .examples({"update_control_layout action=apply theme_path=res://themes/main.tres control_path=UI/Panel",
       "update_control_layout action=layout path=UI/Panel preset=8"})
      .build()));
  return v;
}

} // namespace theme_tools
} // namespace game_develop_autopilot

#endif
