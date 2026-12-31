#include "composition/managed.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/object.hpp>

#include "composition/godot_internal.hpp"
#include "composition/reflection.hpp"
#include "util/api_host_context.hpp"
#include "util/project_path.hpp"
#include "util/scene_path.hpp"

namespace game_develop_autopilot::composition {
namespace {

using namespace godot;
using Json = util::JsonValue;
using util::to_std;
using reflection_detail::encode;
using reflection_detail::decode;

constexpr int64_t kBridgeAbiMin = 2;
constexpr int64_t kBridgeAbiMax = 2;
constexpr const char *kBridgePath = "res://addons/game-develop-autopilot/GdaCSharpBridge.cs";

Variant acquire_bridge() {
  Engine *engine = Engine::get_singleton();
  if (engine && engine->has_singleton("GdaCSharpBridge")) return engine->get_singleton("GdaCSharpBridge");
  auto *loader = ResourceLoader::get_singleton();
  if (!loader || !util::normalize_project_path(kBridgePath, false, false).valid() || !loader->exists(kBridgePath))
    throw RuntimeError("C# bridge unavailable: deploy the addon and build the .NET project");
  Ref<Script> script = loader->load(kBridgePath);
  if (script.is_null() || !script->is_class("CSharpScript") || !script->is_tool() || !script->can_instantiate())
    throw RuntimeError("C# bridge requires a .NET editor and a compiled GdaCSharpBridge");
  return script->call("new");
}

Dictionary invoke_bridge(const Variant &bridge, const StringName &method, const Array &args) {
  auto *instance = bridge.get_validated_object();
  if (!instance || !instance->has_method(method)) throw RuntimeError("missing C# bridge method: " + to_std(method));
  Variant result = instance->callv(method, args);
  if (result.get_type() != Variant::DICTIONARY) throw RuntimeError("invalid C# bridge reply");
  Dictionary reply = result;
  Variant conversion = reply.get("conversion_error", Variant());
  if (conversion.get_type() != Variant::NIL)
    throw RuntimeError("C# conversion failed: " + to_std(conversion.operator String()));
  Variant ok = reply.get("ok", Variant());
  if (ok.get_type() != Variant::BOOL) throw RuntimeError("missing C# bridge status");
  if (!ok.operator bool()) {
    Variant error = reply.get("error", Variant());
    if (error.get_type() == Variant::STRING || error.get_type() == Variant::STRING_NAME) {
      auto message = to_std(error.operator String());
      if (!message.empty()) throw RuntimeError(message);
    }
    throw RuntimeError("C# bridge operation failed");
  }
  return reply;
}

Json members(Script *script, const std::string &kind, const std::string &name, std::vector<Variant> &keep_alive) {
  const bool exact = !kind.empty() && kind != "what";
  const std::string category = exact ? (kind == "property" ? "properties" : kind + "s")
                                     : (name.empty() ? "properties" : name);
  Array entries;
  if (category == "properties") entries = script->get_script_property_list();
  else if (category == "methods") entries = script->get_script_method_list();
  else if (category == "signals") entries = script->get_script_signal_list();
  else throw RuntimeError("invalid managed discovery category");
  Json::Array out;
  for (int i = 0; i < entries.size(); ++i) {
    Dictionary entry = entries[i];
    int usage = entry.get("usage", 0);
    if (usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) continue;
    if (!exact) out.push_back(encode(entry, keep_alive));
    else if (to_std(entry["name"].operator String()) == name) return encode(entry, keep_alive);
  }
  if (exact) throw RuntimeError("member not exposed in C# script metadata: " + name);
  return out;
}

Json run_managed(const Json &step, std::vector<Variant> &keep_alive) {
  const auto &ref = step.At("ref");
  const auto &path = ref.At("value").GetString();
  const auto &verb = step.At("verb").GetString();
  const auto *member = step.Find("member");
  const auto kind = member && member->Contains("kind") ? member->At("kind").GetString() : std::string{};
  const auto name = member && member->Contains("name") ? member->At("name").GetString() : std::string{};
  const std::string &dimension = ref.At("dimension").GetString();
  if (dimension != "managed" || !godot_internal::contains({"get", "set", "list", "call"}, verb) ||
      (kind == "what" && !godot_internal::contains(godot_internal::managed_kinds, name)) ||
      kind.size() > 32 || name.size() > 128 ||
      name.find(char(0)) != std::string::npos || kind.find(char(0)) != std::string::npos)
    throw RuntimeError("invalid managed operation or member");
  if (path.empty() || path.find(char(0)) != std::string::npos || path.find_first_of(":%\\") != std::string::npos ||
      path.find("..") != std::string::npos || path.find("//") != std::string::npos)
    throw RuntimeError("invalid managed scene path");
  if (!util::godot_api_available()) throw RuntimeError("Godot API is unavailable");
  auto *editor = EditorInterface::get_singleton();
  Node *root = editor ? editor->get_edited_scene_root() : nullptr;
  Node *node = util::resolve_scene_node(path, root);
  if (!node || node->is_queued_for_deletion()) throw RuntimeError("managed scene node not found");
  Variant script_value = node->get_script();
  auto *script = Object::cast_to<Script>(script_value.get_validated_object());
  if (!script || !script->is_class("CSharpScript")) throw RuntimeError("target does not have a C# script");
  if (verb == "list") return members(script, kind, name, keep_alive);
  if (!script->is_tool() || !script->can_instantiate())
    throw RuntimeError("managed access in the editor requires a compiled [Tool] C# script");
  String field = String::utf8(name.c_str());
  const auto normalized = to_std(field.to_snake_case());
  reflection_detail::check_access(node, normalized, verb != "get");
  if (godot_internal::contains({"dispose", "get_type", "get", "get_indexed", "call_v", "invoke"}, normalized))
    throw RuntimeError("restricted managed member");
  Array args;
  args.append(node);
  args.append(StringName(field));
  if (verb == "call") {
    Array values;
    const Json *items = step.Find("call_args");
    if (items && !items->IsNull()) {
      if (!items->IsArray() || items->Size() > godot_internal::managed_arg_limit) throw RuntimeError("invalid managed call_args");
      for (const auto &item : items->GetArray()) values.append(decode(item, Variant::NIL));
    }
    args.append(values);
  } else {
    if (verb == "set") {
      const auto *hint = step.Find("type_hint");
      Dictionary metadata;
      Array properties = node->get_property_list();
      for (int i = 0; i < properties.size(); ++i) {
        Dictionary property = properties[i];
        if (property["name"].operator String() != field) continue;
        int usage = property.get("usage", 0);
        if (usage & (PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY))
          throw RuntimeError("managed property is not writable");
        metadata = property;
        break;
      }
      args.append(reflection_detail::decode_member(step.At("value"), metadata, hint ? hint->GetString() : ""));
    }
    args.append(false);
  }
  Variant bridge = acquire_bridge();
  Dictionary probe = invoke_bridge(bridge, "ping", Array());
  Variant version = probe.get("abi", Variant());
  if (version.get_type() != Variant::INT) throw RuntimeError("missing C# bridge ABI version");
  const int64_t abi = version.operator int64_t();
  if (abi < kBridgeAbiMin || abi > kBridgeAbiMax) throw RuntimeError("incompatible C# bridge ABI: " + std::to_string(abi));
  if (!args[0].get_validated_object() || node->is_queued_for_deletion() || editor->get_edited_scene_root() != root ||
      (node != root && !root->is_ancestor_of(node))) throw RuntimeError("managed target expired");
  const char *method = verb == "call" ? "call_method" : verb == "set" ? "set_prop" : "get_prop";
  Dictionary reply = invoke_bridge(bridge, method, args);
  if (verb != "get" && editor->get_edited_scene_root() == root) editor->mark_scene_as_unsaved();
  if (verb == "set") return true;
  if (!reply.has("value")) throw RuntimeError("missing C# bridge result");
  return encode(reply["value"], keep_alive);
}

}

util::JsonValue managed(const util::JsonValue &step, std::vector<godot::Variant> &keep_alive) {
  try {
    Json result(Json::object_tag);
    result["value"] = run_managed(step, keep_alive);
    result["ok"] = true;
    return result;
  } catch (const std::exception &error) {
    return Json::Object{{"ok", false}, {"error", error.what()}};
  }
}

}
