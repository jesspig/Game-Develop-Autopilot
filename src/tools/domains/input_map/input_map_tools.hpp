#ifndef GDA_INPUT_MAP_TOOLS_HPP
#define GDA_INPUT_MAP_TOOLS_HPP

#include <functional>
#include <initializer_list>
#include "util/json_value.hpp"
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "tools/domains/input_map/input_map_ops.hpp"
#include <tools/base/tool_spec.hpp>

namespace game_develop_autopilot {
namespace input_map_tools {

namespace {

const std::vector<ParamSpec> kSaveInputMapParams = {
    {"actions", "array", "Optional whitelist of action names to persist; when omitted, actions prefixed with 'ui_' or containing '/' are skipped", false},
};

const std::vector<ParamSpec> kGetInputMapParams = {
    {"name", "string", "Action name: for action='list' it filters to [name] when the action exists and [] otherwise; for action='has' it is the action to test; for action='query' it is the required name of the persisted action whose configuration is read from ProjectSettings input/<name>", false},
};

const std::vector<ParamSpec> kSetInputMapActionParams = {
    {"name", "string", "Action name identifier to create or update, e.g. 'mario_jump'", true},
    {"events", "array", "Optional array of input event objects to append, each with a concrete 'class' field, e.g. {'class':'InputEventKey','keycode':'KEY_A'}; keycode and physical_keycode accept numeric codes or KEY_* names; unknown key names are rejected; when omitted no events are bound", false},
    {"deadzone", "number", "Optional deadzone 0.0 to 1.0, the analog threshold below which input is ignored; defaults to 0.5 for a newly created action, existing deadzone is kept when omitted", false},
    {"persist", "boolean", "Whether to write ProjectSettings input/<action> and save to disk (default: false); false only modifies the editor InputMap at runtime", false},
};

const std::vector<ParamSpec> kEraseInputMapParams = {
    {"name", "string", "Action name identifier to erase, e.g. 'mario_jump'", true},
    {"event_index", "integer", "Zero-based index of the event to remove for action='event' within the action's event list", false},
};

inline std::vector<std::string> input_map_actions(
    std::initializer_list<const char *> actions) {
  std::vector<std::string> out;
  out.reserve(actions.size());
  for (const char *action : actions) {
    out.emplace_back(action);
  }
  return out;
}

inline std::vector<std::string> input_map_examples(
    std::initializer_list<const char *> examples) {
  std::vector<std::string> out;
  out.reserve(examples.size());
  for (const char *example : examples) {
    out.emplace_back(example);
  }
  return out;
}

inline ToolSpec input_map_action_spec(
    ToolSpec spec, std::initializer_list<const char *> actions,
    std::initializer_list<const char *> examples) {
  spec.raw_schema = schema::build_action_schema(
      input_map_actions(actions), spec.params,
      "Action to perform; per-action parameters are documented in the tool "
      "description");
  spec.examples = input_map_examples(examples);
  return spec;
}

} // namespace

inline std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> make_tools() {
  std::vector<std::unique_ptr<::game_develop_autopilot::ToolBase>> v;
  v.reserve(4);
  v.push_back(make_spec_tool(input_map_action_spec(
          ToolSpec::builder()
              .name("get_input_map")
              .desc("Read input action names from the editor project InputMap, actions: list (all action names including built-in 'ui_*'; with name it returns [name] when the action exists and [] otherwise), has (boolean existence check for name, reported as result and found) and query (requires name; reads the persisted configuration of input/<name> from ProjectSettings and returns deadzone, events and the full config, so custom actions not loaded into the editor InputMap can be verified). A running game process has its own InputMap loaded at startup, so list and has reflect only the editor project state.")
              .category("Input")
              .tags({"input", "map", "actions", "get_input_map_actions",
               "has_input_map_action"})
              .side_effect(SideEffect::None)
              .flags(tool_flags::kNone)
              .params(kGetInputMapParams)
              .handler(input_map_ops::handle_get_input_map)
              .build(),
          {"list", "has", "query"},
          {"{\"action\":\"list\"}",
           "{\"action\":\"has\",\"name\":\"mario_jump\"}",
           "{\"action\":\"query\",\"name\":\"mario_jump\"}"})));
  v.push_back(make_spec_tool(input_map_action_spec(
          ToolSpec::builder()
              .name("set_input_map_action")
              .desc("Ensure an input action exists and apply deadzone plus events in one call in the editor project InputMap, actions: set (name is required; events optionally appends each event object with a concrete 'class' plus keycode/physical_keycode KEY_* handling; deadzone optionally sets the analog threshold, 0.5 for a new action and the existing value kept when omitted; persist=false only modifies the editor InputMap at runtime while persist=true also writes ProjectSettings input/<action> and saves). A running game process will not see the change until it restarts. Returns result ok plus action, events_added, deadzone and persisted.")
              .category("Input")
              .tags({"input", "map", "action", "set", "bundle",
               "set_input_map_action_bundle", "add_input_map_action",
               "add_input_map_action_event", "set_input_map_action_deadzone"})
              .side_effect(SideEffect::WritesConfig)
              .flags(tool_flags::kNone)
              .params(kSetInputMapActionParams)
              .handler(input_map_ops::handle_set_input_map_action)
              .build(),
          {"set"},
          {"{\"action\":\"set\",\"name\":\"mario_jump\",\"events\":[{\"class\":\"InputEventKey\",\"keycode\":\"KEY_SPACE\"}],\"persist\":true}",
           "{\"action\":\"set\",\"name\":\"mario_jump\",\"deadzone\":0.3}"})));
  v.push_back(make_spec_tool(input_map_action_spec(
          ToolSpec::builder()
              .name("erase_input_map")
              .desc("Remove input map content from the editor project InputMap and persist the change to project settings, actions: action (erase the whole action given by name and clear its input/<action> setting) and event (remove the event at the zero-based event_index from the action given by name; an out-of-range index returns an error). A running game process will not see the change until it restarts. Returns result ok.")
              .category("Input")
              .tags({"input", "map", "erase", "action", "event",
               "erase_input_map_action", "erase_input_map_action_event"})
              .side_effect(SideEffect::WritesConfig)
              .flags(tool_flags::kNone)
              .params(kEraseInputMapParams)
              .handler(input_map_ops::handle_erase_input_map)
              .build(),
          {"action", "event"},
          {"{\"action\":\"action\",\"name\":\"mario_jump\"}",
           "{\"action\":\"event\",\"name\":\"mario_jump\",\"event_index\":0}"})));
  v.push_back(make_spec_tool(ToolSpec::builder()
      .name("save_input_map")
      .desc("Write the current editor InputMap into ProjectSettings and save it to disk. Optional 'actions' restricts persistence to the listed action names; when omitted, actions prefixed with 'ui_' or containing '/' are skipped. Returns 'result' set to 'persisted', plus 'actions_persisted', 'readback_verified', 'skipped' and 'save_error' fields. The running game loads persisted actions at startup; the editor does not reload them until restart.")
      .category("Input")
      .tags({"input", "map", "persist", "save"})
      .side_effect(SideEffect::WritesConfig)
      .flags(tool_flags::kNone)
      .params(kSaveInputMapParams)
      .handler(input_map_ops::handle_persist)
      .build()));
  return v;
}

} // namespace input_map_tools
} // namespace game_develop_autopilot

#endif
