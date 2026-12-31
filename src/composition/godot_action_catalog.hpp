#pragma once

#include <string>

#include "composition/action_protocol.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot::composition {

inline util::JsonValue godot_action_catalog(const std::string &instance_id) {
  const std::string safe_id = instance_id.empty() ? "godot-editor" : instance_id;
  const std::string text = R"json({
    "surface": "actions",
    "protocol_version": 1,
    "backend": "godot",
    "backend_version": "godot-gdextension",
    "confirmation_default": "optional",
    "sensitive_dimensions": ["resource", "script", "runtime_input"],
    "extensions": {"capabilities": {"methods": [], "features": []}},
    "actions": [
      {
        "name": "NodeRead",
        "description": "Read a scene node property or tree branch",
        "read_only": true,
        "confirmation": "optional",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"value": {"type": "string"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "node_property",
            "description": "Property on a scene node",
            "target_required": true,
            "input_schema": {"type": "object", "properties": {"property": {"type": "string"}}, "required": ["property"], "additionalProperties": false}
          },
          {
            "name": "node_tree",
            "description": "Scene node subtree",
            "target_required": false,
            "input_schema": {"type": "object", "properties": {"depth": {"type": "integer", "minimum": 0, "maximum": 64}}, "additionalProperties": false}
          }
        ]
      },
      {
        "name": "NodeWrite",
        "description": "Write a scene node property",
        "read_only": false,
        "confirmation": "required",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"applied": {"type": "boolean"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "node_property",
            "description": "Property on a scene node",
            "target_required": true,
            "input_schema": {"type": "object", "properties": {"property": {"type": "string"}, "value": {"type": "string"}}, "required": ["property", "value"], "additionalProperties": false}
          }
        ]
      },
      {
        "name": "ResourceQuery",
        "description": "Query a project resource",
        "read_only": true,
        "confirmation": "optional",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"path": {"type": "string"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "resource",
            "description": "Resource path under res://",
            "target_required": true,
            "input_schema": {"type": "object", "properties": {}, "additionalProperties": false}
          }
        ]
      },
      {
        "name": "ResourceSave",
        "description": "Save a project resource",
        "read_only": false,
        "confirmation": "required",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"saved": {"type": "boolean"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "resource",
            "description": "Resource path under res://",
            "target_required": true,
            "input_schema": {"type": "object", "properties": {"content": {"type": "string"}}, "required": ["content"], "additionalProperties": false}
          }
        ]
      },
      {
        "name": "ClassInspect",
        "description": "Inspect a class member",
        "read_only": true,
        "confirmation": "optional",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"type": {"type": "string"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "class_member",
            "description": "Class and member name",
            "target_required": true,
            "input_schema": {"type": "object", "properties": {"member": {"type": "string"}}, "required": ["member"], "additionalProperties": false}
          }
        ]
      },
      {
        "name": "SignalConnect",
        "description": "Connect a signal to a callable",
        "read_only": false,
        "confirmation": "required",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"connected": {"type": "boolean"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "signal",
            "description": "Signal on a scene node",
            "target_required": true,
            "input_schema": {"type": "object", "properties": {"callable": {"type": "string"}}, "required": ["callable"], "additionalProperties": false}
          }
        ]
      },
      {
        "name": "RuntimeInput",
        "description": "Send input to the running project",
        "read_only": false,
        "confirmation": "required",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"delivered": {"type": "boolean"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "runtime_input",
            "description": "Runtime input event",
            "target_required": false,
            "input_schema": {"type": "object", "properties": {"keys": {"type": "string"}, "action": {"type": "string"}}, "additionalProperties": false}
          }
        ]
      },
      {
        "name": "ScriptEval",
        "description": "Evaluate an editor script expression",
        "read_only": false,
        "confirmation": "required",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"value": {"type": "string"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "script",
            "description": "Script source",
            "target_required": false,
            "input_schema": {"type": "object", "properties": {"code": {"type": "string"}}, "required": ["code"], "additionalProperties": false}
          }
        ]
      },
      {
        "name": "EditorLogQuery",
        "description": "Query editor log entries",
        "read_only": true,
        "confirmation": "optional",
        "input_schema": {"type": "object", "properties": {}, "additionalProperties": false},
        "result_schema": {"type": "object", "properties": {"entries": {"type": "array"}}, "additionalProperties": false},
        "dimensions": [
          {
            "name": "editor_log",
            "description": "Editor log stream",
            "target_required": false,
            "input_schema": {"type": "object", "properties": {"severity": {"type": "string", "enum": ["info", "warning", "error"]}}, "additionalProperties": false}
          }
        ]
      }
    ]
  })json";
  util::JsonValue doc = util::JsonValue::Parse(text);
  doc["instance_id"] = util::JsonValue(safe_id);
  return doc;
}

} // namespace game_develop_autopilot::composition
