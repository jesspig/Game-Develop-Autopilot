#ifndef GDA_TEXT_TOOLS_HPP
#define GDA_TEXT_TOOLS_HPP

#include "util/json_value.hpp"
#include <memory>
#include <string>
#include <vector>

#include "tools/domains/text/text_ops.hpp"
#include <tools/base/tool_spec.hpp>

namespace game_develop_autopilot {
namespace text_tools {

namespace {

const std::vector<ParamSpec> kFontParams = {
    {"font_rid", "integer", "Only with action=set_data, action=set_antialiasing or action=set_hinting: RID id returned by action=create", false},
    {"data", "string", "Only with action=set_data: path to a font file (.ttf, .otf, .woff2); action=system_path returns a usable path", false},
    {"antialiasing", "integer", "Only with action=set_antialiasing: font antialiasing mode: 0=none, 1=gray, 2=grayscale, 3=subpixel", false},
    {"hinting", "integer", "Only with action=set_hinting: font hinting mode: 0=none, 1=light, 2=normal", false},
    {"font_name", "string", "Only with action=system_path: system font name (e.g. 'Arial', 'Segoe UI', 'Noto Sans')", false},
    {"weight", "integer", "Only with action=system_path: font weight, 100-900 (default: 400)", false},
    {"stretch", "integer", "Only with action=system_path: font stretch percentage (default: 100)", false},
    {"italic", "boolean", "Only with action=system_path: request italic variant (default: false)", false},
};

const std::vector<ParamSpec> kShapedTextParams = {
    {"direction", "integer", "Only with action=create: text layout direction 0=auto, 1=ltr, 2=rtl (default: 0)", false},
    {"orientation", "integer", "Only with action=create: text orientation 0=horizontal, 1=vertical (default: 0)", false},
    {"shaped_rid", "integer", "Only with action=add_string or action=get_size: RID id returned by action=create", false},
    {"text", "string", "Only with action=add_string: text string to add (may contain Unicode)", false},
    {"font_rid", "integer", "Only with action=add_string: RID id returned by font action=create (configured with action=set_data first)", false},
    {"size", "integer", "Only with action=add_string: font size in pixels", false},
    {"language", "string", "Only with action=add_string: language code (e.g. 'en', 'ar') to improve shaping; omit for auto detection", false},
};

const std::vector<ParamSpec> kTextQueryParams = {
    {"feature", "integer", "Only with action=has_feature: TextServer feature flag (TextServer.Feature enum: 1=simple_layout, 2=bidi_layout, 4=shaped, 8=kerning, 16=ligatures, 32=font_lcd_subpixel, 64=font_autohinter, 128=font_subpixel_positioning, 256=font_system, 512=font_variable, 1024=context_sensitive_cleartype, 2048=fast_path, 4096=shaping_fallback, 8192=unicode_security, 16384=has_rid)", false},
    {"locale", "string", "Only with action=locale_right_to_left: BCP-47 locale code (e.g. 'ar', 'he', 'fa' for RTL; 'en', 'de' for LTR)", false},
};

const std::vector<std::string> kFontActions = {
    "create", "set_data", "set_antialiasing", "set_hinting", "system_path"};
const std::vector<std::string> kShapedTextActions = {
    "create", "add_string", "get_size"};
const std::vector<std::string> kTextQueryActions = {
    "has_feature", "locale_right_to_left"};

} // namespace

inline std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> make_tools() {
  std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> v;
  v.reserve(3);
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("font")
      .desc("Create and configure TextServer font objects in one tool. action selects the operation: 'create' returns a font RID id as result and must run first, every other action requires that id as font_rid; 'set_data' loads a font file (.ttf, .otf, .woff2) from data and assigns its bytes (action=system_path returns a path usable here); 'set_antialiasing' sets antialiasing 0=none, 1=gray, 2=grayscale, 3=subpixel (use 0 for pixel-art fonts); 'set_hinting' sets hinting 0=none, 1=light, 2=normal (apply after set_data); 'system_path' resolves a system-installed font to an absolute file path with optional weight (default 400), stretch (default 100) and italic. Returns the RID id, the resolved path, or 'ok' depending on the action. Example: {\"action\": \"create\"} then {\"action\": \"set_data\", \"font_rid\": 1, \"data\": \"res://fonts/ui.ttf\"}.")
      .category("Text")
      .tags({"text", "font", "rid", "antialiasing", "hinting"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(kFontParams)
      .handler(text_ops::handle_font)
      .raw_schema(schema::build_action_schema(
          kFontActions, kFontParams,
          "create: new TextServer font, returns the RID id; set_data: load a font file into a font; set_antialiasing: set the antialiasing mode; set_hinting: set the hinting mode; system_path: resolve a system font name to a file path"))
      .examples({"font action=create",
       "font action=system_path font_name=Arial"})
      .build()));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("shaped_text")
      .desc("Create and measure shaped text objects in one tool. action selects the operation: 'create' returns a shaped text RID id as result, with optional direction (0=auto, 1=ltr, 2=rtl) and orientation (0=horizontal, 1=vertical); 'add_string' adds a text string to that shaped text (requires shaped_rid, text, font_rid from font action=create configured with action=set_data, and size in pixels; optional language improves shaping) and returns true on success; 'get_size' measures the rendered size of the shaped text as {x, y} pixels and is only meaningful after add_string. Errors when the TextServer is unavailable. Example: {\"action\": \"create\", \"direction\": 1} then {\"action\": \"get_size\", \"shaped_rid\": 1}.")
      .category("Text")
      .tags({"text", "shaped", "rid", "measure", "size"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(kShapedTextParams)
      .handler(text_ops::handle_shaped_text)
      .raw_schema(schema::build_action_schema(
          kShapedTextActions, kShapedTextParams,
          "create: new shaped text object, returns the RID id; add_string: add a string with a font and size; get_size: measure the rendered size"))
      .examples({"shaped_text action=create direction=1",
       "shaped_text action=get_size shaped_rid=1"})
      .build()));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("text_query")
      .desc("Query the active TextServer in one tool. action selects the question: 'has_feature' checks whether a layout or shaping feature is supported and requires feature, a TextServer.Feature enum value (1=simple_layout, 2=bidi_layout, 4=shaped, 8=kerning, 16=ligatures, and more listed in the schema); 'locale_right_to_left' checks whether a locale uses right-to-left text direction and requires a BCP-47 locale code (e.g. 'ar', 'he', 'en'). Both return true or false as result. Example: {\"action\": \"has_feature\", \"feature\": 4} or {\"action\": \"locale_right_to_left\", \"locale\": \"ar\"}.")
      .category("Text")
      .tags({"text", "feature", "locale", "query"})
      .side_effect(SideEffect::None)
      .flags(tool_flags::kNone)
      .params(kTextQueryParams)
      .handler(text_ops::handle_text_query)
      .raw_schema(schema::build_action_schema(
          kTextQueryActions, kTextQueryParams,
          "has_feature: whether the TextServer supports a feature flag; locale_right_to_left: whether a locale is right-to-left"))
      .examples({"text_query action=has_feature feature=4",
       "text_query action=locale_right_to_left locale=ar"})
      .build()));
  return v;
}

} // namespace text_tools
} // namespace game_develop_autopilot

#endif
