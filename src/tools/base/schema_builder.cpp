#include "tools/base/schema_builder.hpp"

#include <unordered_set>

namespace game_develop_autopilot {
namespace schema {

bool is_supported_param_type(const std::string &type) {
  return type == "string" || type == "integer" || type == "number" ||
         type == "boolean" || type == "object" || type == "array" ||
         type == "json";
}

bool validate_param_defs(const std::vector<ParamDef> &params,
                         std::string &error) {
  std::unordered_set<std::string> names;
  for (const ParamDef &param : params) {
    if (param.name.empty()) {
      error = "parameter name must be a non-empty string";
      return false;
    }
    if (!names.insert(param.name).second) {
      error = "duplicate parameter name: " + param.name;
      return false;
    }
    if (!is_supported_param_type(param.type)) {
      error = "unsupported parameter type: " + param.type;
      return false;
    }
  }
  error.clear();
  return true;
}

void add_required_flag(game_develop_autopilot::util::JsonValue &schema, const std::string &name) {
  auto *req = schema.Find("required");
  if (!req) {
    game_develop_autopilot::util::JsonValue arr(game_develop_autopilot::util::JsonValue::array_tag);
    arr.PushBack(game_develop_autopilot::util::JsonValue(name));
    schema["required"] = std::move(arr);
  } else if (req->IsArray()) {

    for (auto &v : req->GetArray()) {
      if (v.IsString() && v.GetString() == name)
        return;
    }
    req->PushBack(game_develop_autopilot::util::JsonValue(name));
  }
}

game_develop_autopilot::util::JsonValue build_schema(const std::vector<ParamDef> &params) {
  game_develop_autopilot::util::JsonValue s(game_develop_autopilot::util::JsonValue::object_tag);
  s["type"] = game_develop_autopilot::util::JsonValue("object");
  s["properties"] = game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
  s["required"] = game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::array_tag);

  auto *props = s.Find("properties");
  if (!props || !props->IsObject())
    return s;

  for (const auto &p : params) {
    game_develop_autopilot::util::JsonValue prop(game_develop_autopilot::util::JsonValue::object_tag);
    if (p.type != "json") {
      prop["type"] = game_develop_autopilot::util::JsonValue(p.type);
    }
    if (!p.description.empty()) {
      prop["description"] = game_develop_autopilot::util::JsonValue(p.description);
    }
    (*props)[p.name] = std::move(prop);

    if (p.required) {
      add_required_flag(s, p.name);
    }
  }

  return s;
}

game_develop_autopilot::util::JsonValue build_schema(std::initializer_list<ParamDef> params) {
  return build_schema(std::vector<ParamDef>(params));
}

game_develop_autopilot::util::JsonValue build_action_schema(const std::vector<std::string> &actions,
                                   const std::vector<ParamDef> &params,
                                   const std::string &description) {
  game_develop_autopilot::util::JsonValue schema = build_schema(params);
  game_develop_autopilot::util::JsonValue action(game_develop_autopilot::util::JsonValue::object_tag);
  action["type"] = game_develop_autopilot::util::JsonValue("string");
  if (!description.empty()) {
    action["description"] = game_develop_autopilot::util::JsonValue(description);
  }
  game_develop_autopilot::util::JsonValue values(game_develop_autopilot::util::JsonValue::array_tag);
  for (const auto &value : actions) {
    values.PushBack(game_develop_autopilot::util::JsonValue(value));
  }
  action["enum"] = std::move(values);
  auto *properties = schema.Find("properties");
  if (properties != nullptr && properties->IsObject()) {
    (*properties)["action"] = std::move(action);
  }
  add_required_flag(schema, "action");
  return schema;
}

} // namespace schema
} // namespace game_develop_autopilot
