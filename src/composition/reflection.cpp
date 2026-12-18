#include "composition/reflection.hpp"

#include <charconv>
#include <limits>
#include <utility>

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/core/object.hpp>

#include "composition/grammar.hpp"
#include "util/api_host_context.hpp"
#include "util/project_path.hpp"
#include "util/scene_path.hpp"
#include "util/variant_json.hpp"

namespace game_develop_autopilot::composition {
namespace reflection_detail {

using namespace godot;
using Json = util::JsonValue;
using util::to_std;
using ::gda::composition::contains;

StringName key(const std::string &text) {
  if (text.empty() || text.find(char(0)) != std::string::npos) throw RuntimeError("invalid empty or NUL name");
  return StringName(String::utf8(text.c_str()));
}

Node *scene_root() {
  auto *editor = EditorInterface::get_singleton();
  Node *root = editor ? editor->get_edited_scene_root() : nullptr;
  if (!root) throw RuntimeError("no editable scene");
  return root;
}

bool in_scene(Node *root, Node *node) {
  return node && (node == root || root->is_ancestor_of(node));
}

Object *resolve_id(const std::string &id) {
  uint64_t number = 0;
  auto end = id.data() + id.size();
  auto parsed = std::from_chars(id.data(), end, number);
  if (parsed.ec != std::errc{} || parsed.ptr != end || !number) throw RuntimeError("invalid object-id");
  Object *object = ObjectDB::get_instance(number);
  if (!object || object->is_queued_for_deletion()) throw RuntimeError("expired object-id");
  if (auto *node = Object::cast_to<Node>(object)) {
    if (in_scene(scene_root(), node)) return node;
  } else if (Object::cast_to<Resource>(object)) {
    return object;
  } else {
    Engine *engine = Engine::get_singleton();
    for (const String &name : engine->get_singleton_list()) {
      if (engine->get_singleton(name) == object) return object;
    }
  }
  throw RuntimeError("object-id is outside the editable scene, resources and engine singletons");
}

Variant resolve(const std::string &dimension, const std::string &value) {
  if (dimension == "object-id") return resolve_id(value);
  if (dimension == "scene") {
    if (value.find_first_of(":%\\") != std::string::npos || value.find("..") != std::string::npos ||
        value.find("//") != std::string::npos)
      throw RuntimeError("invalid scene path");
    Node *node = util::resolve_scene_node(value, scene_root());
    if (!node || node->is_queued_for_deletion()) throw RuntimeError("scene node not found");
    return node;
  }
  if (dimension == "singleton") {
    Engine *engine = Engine::get_singleton();
    StringName name = key(value);
    if (!engine->has_singleton(name)) throw RuntimeError("singleton not found");
    return engine->get_singleton(name);
  }
  if (dimension == "resource") {
    if (value.compare(0, 6, "res://") || value.size() == 6 || value[6] == '/' ||
        value.find_first_of(":\\", 6) != std::string::npos)
      throw RuntimeError("resource requires a res:// file");
    auto path = util::normalize_project_path(value, false, false);
    if (!path.valid() || path.value != value) throw RuntimeError("invalid project resource path");
    auto *loader = ResourceLoader::get_singleton();
    String file = String::utf8(value.c_str());
    if (!loader || !loader->exists(file)) throw RuntimeError("resource not found");
    Ref<Resource> resource = loader->load(file);
    if (resource.is_null()) throw RuntimeError("resource load failed");
    return resource.ptr();
  }
  throw RuntimeError("unsupported reflection target");
}

Json encode(const Variant &value, std::vector<Variant> &keep_alive, int depth) {
  if (depth >= 64) throw RuntimeError("cyclic or too deeply nested result");
  if (value.get_type() == Variant::OBJECT) {
    Object *object = value.get_validated_object();
    if (!object) return nullptr;
    Json result(Json::Object{{"class", to_std(object->get_class())},
                             {"object_id", std::to_string(object->get_instance_id())}});
    if (auto *node = Object::cast_to<Node>(object)) {
      result["name"] = to_std(node->get_name());
      auto *editor = EditorInterface::get_singleton();
      Node *root = editor ? editor->get_edited_scene_root() : nullptr;
      if (root && in_scene(root, node)) result["path"] = to_std(root->get_path_to(node));
    } else if (auto *resource = Object::cast_to<Resource>(object)) {
      result["path"] = to_std(resource->get_path());
      keep_alive.push_back(value);
    }
    return result;
  }
  if (value.get_type() == Variant::ARRAY) {
    Array array = value;
    Json::Array out;
    out.reserve(array.size());
    for (int i = 0; i < array.size(); ++i) out.push_back(encode(array[i], keep_alive, depth + 1));
    return out;
  }
  if (value.get_type() == Variant::DICTIONARY) {
    Dictionary dict = value;
    Array keys = dict.keys();
    Json out(Json::object_tag);
    for (int i = 0; i < keys.size(); ++i) {
      Variant field = keys[i];
      if (field.get_type() != Variant::STRING && field.get_type() != Variant::STRING_NAME)
        throw RuntimeError("JSON requires string dictionary keys");
      out[to_std(field.operator String())] = encode(dict[field], keep_alive, depth + 1);
    }
    return out;
  }
  if (value.get_type() == Variant::STRING) return to_std(value.operator String());
  return VariantJson::serialize(value);
}

Variant::Type declared_type(const Dictionary &info) {
  int type = info.get("type", Variant(0));
  if (type < 0 || type >= Variant::VARIANT_MAX) throw RuntimeError("invalid declared type");
  return static_cast<Variant::Type>(type);
}

Variant decode(const Json &input, Variant::Type type, const std::string &hint) {
  if (!hint.empty()) {
    if (type == Variant::NIL) {
      for (int i = 1; i < Variant::VARIANT_MAX; ++i) {
        auto candidate = static_cast<Variant::Type>(i);
        if (to_std(Variant::get_type_name(candidate)) == hint) {
          type = candidate;
          break;
        }
      }
    }
    if (type == Variant::NIL || hint != to_std(Variant::get_type_name(type)))
      throw RuntimeError("type_hint does not match the declared type");
  }
  if (input.IsNull() && (type == Variant::NIL || type == Variant::OBJECT)) return Variant();
  if (input.IsString() && input.GetString().find(char(0)) != std::string::npos) throw RuntimeError("NUL string");
  if (type == Variant::OBJECT || (type == Variant::NIL && input.Contains("object_id"))) {
    const Json &id = input.At("object_id");
    return resolve_id(id.IsInt() ? std::to_string(id.GetInt()) : id.GetString());
  }
  if (type == Variant::CALLABLE || type == Variant::SIGNAL || type == Variant::RID)
    throw RuntimeError("executable and raw handle arguments are not supported");
  if ((type == Variant::STRING || type == Variant::STRING_NAME || type == Variant::NODE_PATH) && !input.IsString())
    throw RuntimeError("expected string");
  if (type == Variant::NIL || type == Variant::ARRAY || type == Variant::DICTIONARY) {
    if (input.IsArray() && type != Variant::DICTIONARY) {
      Array array;
      for (const auto &item : input.GetArray()) array.append(decode(item, Variant::NIL));
      return array;
    }
    if (input.IsObject() && type != Variant::ARRAY) {
      Dictionary dict;
      for (const auto &[name, item] : input.GetObject()) dict[String::utf8(name.c_str())] = decode(item, Variant::NIL);
      return dict;
    }
    if (type != Variant::NIL) throw RuntimeError("expected matching JSON container");
    return VariantJson::deserialize(input);
  }
  if (type >= Variant::PACKED_BYTE_ARRAY) {
    for (const auto &item : input.GetArray()) {
      if (type == Variant::PACKED_BYTE_ARRAY && (!item.IsInt() || item.GetInt() < 0 || item.GetInt() > 255))
        throw RuntimeError("invalid byte");
      if (type == Variant::PACKED_INT32_ARRAY && (!item.IsInt() || item.GetInt() < std::numeric_limits<int32_t>::min() ||
                                                 item.GetInt() > std::numeric_limits<int32_t>::max()))
        throw RuntimeError("invalid int32");
      if (type == Variant::PACKED_INT64_ARRAY && !item.IsInt()) throw RuntimeError("invalid int64");
      if ((type == Variant::PACKED_FLOAT32_ARRAY || type == Variant::PACKED_FLOAT64_ARRAY) && !item.IsNumber())
        throw RuntimeError("invalid number");
      if (type == Variant::PACKED_STRING_ARRAY && !item.IsString()) throw RuntimeError("invalid string");
      if (type == Variant::PACKED_VECTOR2_ARRAY) decode(item, Variant::VECTOR2);
      if (type == Variant::PACKED_VECTOR3_ARRAY) decode(item, Variant::VECTOR3);
      if (type == Variant::PACKED_VECTOR4_ARRAY) decode(item, Variant::VECTOR4);
      if (type == Variant::PACKED_COLOR_ARRAY) decode(item, Variant::COLOR);
    }
  }
  return VariantJson::deserialize_strict(input, to_std(Variant::get_type_name(type)));
}

Variant decode_member(const Json &input, const Dictionary &info, const std::string &hint) {
  Variant value = decode(input, declared_type(info), hint);
  if (value.get_type() == Variant::OBJECT) {
    Object *instance = value.get_validated_object();
    String expected = info.get("class_name", "");
    if (!instance || (!expected.is_empty() && !instance->is_class(expected))) throw RuntimeError("object class mismatch");
  }
  return value;
}

Dictionary lookup(const Array &entries, const StringName &name) {
  for (int i = 0; i < entries.size(); ++i) {
    Dictionary entry = entries[i];
    if (entry["name"].operator StringName() == name) return entry;
  }
  throw RuntimeError("member not found: " + to_std(name));
}

void annotate(Json &entry) {
  const Json *type = entry.Find("type");
  if (type && type->IsInt() && type->GetInt() >= 0 && type->GetInt() < Variant::VARIANT_MAX) {
    auto code = static_cast<Variant::Type>(type->GetInt());
    entry["type_name"] = to_std(Variant::get_type_name(code));
  }
  if (auto *args = entry.Find("args"); args && args->IsArray()) {
    for (auto &argument : args->GetArray()) annotate(argument);
  }
  if (auto *result = entry.Find("return")) annotate(*result);
}

Json discover(Object *object, const StringName &cls, const std::string &kind,
              const std::string &name, std::vector<Variant> &keep_alive) {
  auto *db = ClassDBSingleton::get_singleton();
  if (!db || !db->class_exists(cls)) throw RuntimeError("class not found: " + to_std(cls));
  const bool exact = !kind.empty() && kind != "what";
  const std::string what = exact ? (kind == "property" ? "properties" : kind + "s")
                                 : (name.empty() ? "properties" : name);
  if (what == "class") {
    return Json::Object{{"class", to_std(cls)}, {"parent", to_std(db->get_parent_class(cls))},
                        {"can_instantiate", db->can_instantiate(cls)}, {"enabled", db->is_class_enabled(cls)},
                        {"api_type", static_cast<int>(db->class_get_api_type(cls))}};
  }
  if (what == "inheriters") return encode(db->get_inheriters_from_class(cls), keep_alive);
  if (what == "constants" || what == "enums") {
    Json result(Json::object_tag);
    if (what == "constants") {
      for (const auto &item : db->class_get_integer_constant_list(cls))
        result[to_std(item)] = db->class_get_integer_constant(cls, item);
    } else {
      for (const auto &item : db->class_get_enum_list(cls)) {
        Json values(Json::object_tag);
        for (const auto &constant : db->class_get_enum_constants(cls, item))
          values[to_std(constant)] = db->class_get_integer_constant(cls, constant);
        result[to_std(item)] = Json::Object{{"bitfield", db->is_class_enum_bitfield(cls, item)},
                                             {"values", std::move(values)}};
      }
    }
    return result;
  }
  Array entries;
  if (what == "properties") entries = object ? object->get_property_list() : db->class_get_property_list(cls);
  else if (what == "methods") entries = object ? object->get_method_list() : db->class_get_method_list(cls);
  else if (what == "signals") entries = object ? object->get_signal_list() : db->class_get_signal_list(cls);
  else throw RuntimeError("unsupported discovery category");
  if (exact) {
    Json entry = encode(lookup(entries, key(name)), keep_alive);
    annotate(entry);
    return entry;
  }
  Json::Array result;
  for (int i = 0; i < entries.size(); ++i) {
    Dictionary entry = entries[i];
    int usage = entry.get("usage", 0);
    if (usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) continue;
    result.push_back(encode(entry, keep_alive));
    annotate(result.back());
  }
  return result;
}

bool mutable_singleton(const std::string &cls) {
  return contains({"Engine", "Input", "InputMap", "RenderingServer", "AudioServer",
                   "PhysicsServer2D", "PhysicsServer3D", "TranslationServer"}, cls);
}

void check_access(Object *object, const std::string &name, bool write) {
  if (name.empty() || name.front() == '_' || name.find(char(0)) != std::string::npos)
    throw RuntimeError("invalid or internal member");
  if (object->is_class("Script") || object->is_class("GDExtension") || object->is_class("EditorSettings"))
    throw RuntimeError("restricted object");
  const std::string cls = to_std(object->get_class());
  if (contains({"OS", "JavaScriptBridge", "Marshalls", "ResourceLoader", "ResourceSaver",
                "ClassDB", "ResourceUID", "IP", "GDExtensionManager"}, cls))
    throw RuntimeError("restricted singleton");
  if (auto *node = Object::cast_to<Node>(object); node && !in_scene(scene_root(), node))
    throw RuntimeError("node outside the editable scene");
  if (write && !Object::cast_to<Node>(object) && !Object::cast_to<Resource>(object) && !mutable_singleton(cls))
    throw RuntimeError("singleton mutation is restricted");
  if (contains({"free", "queue_free", "call", "callv", "call_deferred", "call_thread_safe",
                "call_deferred_thread_group", "set", "set_indexed", "set_deferred", "set_thread_safe",
                "set_deferred_thread_group", "emit_signal", "emit_signal_thread_safe",
                "emit_signal_deferred_thread_group", "set_script", "script", "set_path", "take_over_path",
                "set_path_cache", "set_scene_file_path", "register_script_language", "unregister_script_language",
                "set_owner", "owner", "add_child", "add_sibling", "remove_child", "reparent",
                "replace_by", "duplicate", "duplicate_deep", "instantiate", "propagate_call",
                "notification", "propagate_notification", "request_ready", "rpc", "rpc_id",
                "register_singleton", "unregister_singleton", "reference", "unreference", "init_ref"}, name))
    throw RuntimeError("restricted reflection member: " + name);
  if (write && contains({"resource_path", "scene_file_path"}, name)) throw RuntimeError("restricted path mutation");
  for (const char *part : {"save", "load", "export", "import", "to_file", "from_file", "to_disk", "capture"}) {
    if (name.find(part) != std::string::npos) throw RuntimeError("file operations require a dedicated verb");
  }
}

Variant property(Variant target, const std::string &name, const Json *input, const std::string &hint) {
  Object *object = target.get_validated_object();
  const size_t split = name.find_first_of(".:");
  const auto base = name.substr(0, split);
  check_access(object, base, input != nullptr);
  StringName field = key(base);
  Dictionary info = lookup(object->get_property_list(), field);
  int usage = info.get("usage", 0);
  if (input && (usage & PROPERTY_USAGE_READ_ONLY)) throw RuntimeError("read-only property");
  bool valid = false;
  Variant current = target.get_named(field, valid);
  if (!valid) throw RuntimeError("property read failed: " + base);
  if (split != std::string::npos) {
    if (current.get_type() == Variant::OBJECT || current.get_type() == Variant::DICTIONARY ||
        current.get_type() == Variant::ARRAY) throw RuntimeError("indexed access requires a value type");
    StringName component = key(name.substr(split + 1));
    Variant part = current.get_named(component, valid);
    if (!valid) throw RuntimeError("unknown property component");
    if (!input) return part;
    current.set_named(component, decode(*input, part.get_type(), hint), valid);
    if (!valid) throw RuntimeError("component assignment failed");
  } else {
    if (!input) return current;
    current = decode_member(*input, info, hint);
  }
  if (!target.get_validated_object()) throw RuntimeError("object expired before assignment");
  target.set_named(field, current, valid);
  if (!valid) throw RuntimeError("property assignment failed: " + base);
  Object *updated = target.get_validated_object();
  if (!updated) throw RuntimeError("object expired during assignment");
  if (Object::cast_to<Node>(updated)) EditorInterface::get_singleton()->mark_scene_as_unsaved();
  Variant actual = target.get_named(field, valid);
  if (!valid) throw RuntimeError("property readback failed");
  if (split == std::string::npos) return actual;
  Variant component = actual.get_named(key(name.substr(split + 1)), valid);
  if (!valid) throw RuntimeError("component readback failed");
  return component;
}

Variant invoke(Variant target, const std::string &name, bool signal, const Json *args) {
  Object *object = target.get_validated_object();
  StringName member = key(name);
  if (signal ? !object->has_signal(member) : !object->has_method(member))
    throw RuntimeError("member not found: " + name);
  Dictionary signature = lookup(signal ? object->get_signal_list() : object->get_method_list(), member);
  int flags = signature.get("flags", 0);
  check_access(object, name, signal || !(flags & METHOD_FLAG_CONST));
  if (!signal && ((flags & (METHOD_FLAG_STATIC | METHOD_FLAG_VIRTUAL)) ||
                  !ClassDBSingleton::get_singleton()->class_has_method(object->get_class(), member)))
    throw RuntimeError("only native instance methods can be invoked");
  Array params = signature.get("args", Array());
  Array defaults = signature.get("default_args", Array());
  if (args && !args->IsNull() && !args->IsArray()) throw RuntimeError("call_args must be an array");
  const int count = args && args->IsArray() ? static_cast<int>(args->Size()) : 0;
  if (count < params.size() - defaults.size() || (count > params.size() && !(flags & METHOD_FLAG_VARARG)))
    throw RuntimeError("argument count mismatch for " + name);
  std::vector<Variant> values;
  values.reserve(count + 1);
  if (signal) values.emplace_back(member);
  for (int i = 0; i < count; ++i) {
    Dictionary param;
    if (i < params.size()) param = params[i];
    values.push_back(decode_member((*args)[i], param));
  }
  std::vector<const Variant *> pointers;
  pointers.reserve(values.size());
  for (const Variant &value : values) pointers.push_back(&value);
  Variant result;
  GDExtensionCallError error{};
  target.callp(signal ? StringName("emit_signal") : member, pointers.data(),
               static_cast<int>(pointers.size()), result, error);
  if (error.error != GDEXTENSION_CALL_OK)
    throw RuntimeError("call failed for " + name + " (error " + std::to_string(error.error) +
                       ", argument " + std::to_string(error.argument) + ")");
  if (signal && int(result) != 0) throw RuntimeError("signal emission failed: " + name);
  if (!(flags & METHOD_FLAG_CONST) && Object::cast_to<Node>(target.get_validated_object()))
    EditorInterface::get_singleton()->mark_scene_as_unsaved();
  return result;
}

std::string optional_text(const Json &input, const char *field) {
  const auto *value = input.Find(field);
  return value ? value->GetString() : std::string{};
}

Json run(const Json &step, std::vector<Variant> &keep_alive) {
  const auto &verb = step.At("verb").GetString();
  const auto &ref = step.At("ref");
  const auto &dimension = ref.At("dimension").GetString();
  const auto &value = ref.At("value").GetString();
  const Json *member = step.Find("member");
  const std::string name = member ? optional_text(*member, "name") : "";
  const std::string kind = member ? optional_text(*member, "kind") : "";
  if (value.empty() || value.find(char(0)) != std::string::npos) throw RuntimeError("missing target");
  if (!util::godot_api_available()) throw RuntimeError("Godot API is unavailable");
  if (verb == "list") {
    if (value == "*" && dimension == "class") return encode(ClassDBSingleton::get_singleton()->get_class_list(), keep_alive);
    if (value == "*" && dimension == "singleton") return encode(Engine::get_singleton()->get_singleton_list(), keep_alive);
    if (dimension == "class") return discover(nullptr, key(value), kind, name, keep_alive);
  }
  auto apply = [&](const Variant &target) -> Json {
    Object *object = target.get_validated_object();
    if (!object || object->is_queued_for_deletion()) throw RuntimeError("invalid target");
    if (verb == "list") return discover(object, object->get_class(), kind, name, keep_alive);
    if (verb == "get" && name.empty()) return encode(target, keep_alive);
    if (verb == "get" || verb == "set") {
      const auto *input = verb == "set" ? &step.At("value") : nullptr;
      return encode(property(target, name, input, optional_text(step, "type_hint")), keep_alive);
    }
    if (verb == "call" || verb == "signal")
      return encode(invoke(target, name, verb == "signal", step.Find("call_args")), keep_alive);
    throw RuntimeError("unsupported reflection verb");
  };
  if (dimension != "group") {
    Variant target = resolve(dimension, value);
    if (dimension == "resource") keep_alive.push_back(target);
    return apply(target);
  }
  Node *root = scene_root();
  SceneTree *tree = root->get_tree();
  if (!tree) throw RuntimeError("scene tree unavailable");
  Array nodes = tree->get_nodes_in_group(key(value));
  Json::Array results;
  for (int i = 0; i < nodes.size(); ++i) {
    Node *node = Object::cast_to<Node>(nodes[i].get_validated_object());
    if (in_scene(scene_root(), node)) results.push_back(apply(nodes[i]));
  }
  return results;
}

}

util::JsonValue reflect(const util::JsonValue &step, std::vector<godot::Variant> &keep_alive) {
  using reflection_detail::Json;
  try {
    Json result(Json::object_tag);
    result["value"] = reflection_detail::run(step, keep_alive);
    result["ok"] = true;
    return result;
  } catch (const std::exception &error) {
    return Json::Object{{"ok", false}, {"error", error.what()}};
  }
}

}
