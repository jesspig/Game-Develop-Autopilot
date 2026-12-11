#include "tools/domains/api/api_ops.hpp"

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "tools/base/tool_args.hpp"
#include "util/json_value.hpp"
#include "util/tool_outcome.hpp"
#include "util/variant_json.hpp"

namespace godot_autopilot {
namespace api_ops {
namespace {

godot::Object *resolve_object(const util::JsonValue &args, util::JsonValue &error) {
  Args checked(args, {});
  const std::string locator = checked.get_string("locator", "");
  if (locator.rfind("scene:", 0) == 0) {
    const std::string path = locator.substr(6);
    godot::SceneTree *tree = godot::Object::cast_to<godot::SceneTree>(godot::Engine::get_singleton()->get_main_loop());
    godot::Node *root = tree != nullptr ? tree->get_edited_scene_root() : nullptr;
    if (root == nullptr) { error["error"] = util::JsonValue("no edited scene root"); return nullptr; }
    godot::Node *node = root->get_node_or_null(godot::NodePath(path.c_str()));
    if (node == nullptr) { error["error"] = util::JsonValue("node not found: " + path); return nullptr; }
    return node;
  }
  if (locator.rfind("singleton:", 0) == 0) {
    const std::string name = locator.substr(10);
    godot::Object *object = godot::Engine::get_singleton()->get_singleton(godot::StringName(name.c_str()));
    if (object == nullptr) { error["error"] = util::JsonValue("singleton not found: " + name); return nullptr; }
    return object;
  }
  if (locator.rfind("resource:", 0) == 0) {
    const std::string path = locator.substr(9);
    godot::Ref<godot::Resource> resource = godot::ResourceLoader::get_singleton()->load(path.c_str());
    if (!resource.is_valid()) { error["error"] = util::JsonValue("resource not found: " + path); return nullptr; }
    return resource.ptr();
  }
  error["error"] = util::JsonValue("unsupported locator: " + locator);
  return nullptr;
}

util::JsonValue failure(const std::string &message) {
  util::JsonValue out(util::JsonValue::object_tag);
  out["error"] = util::JsonValue(message);
  return out;
}

} // namespace

util::JsonValue handle_call(const util::JsonValue &args) {
  util::JsonValue error;
  godot::Object *object = resolve_object(args, error);
  if (object == nullptr) return error;
  Args checked(args, {});
  const std::string method = checked.get_string("method", "");
  if (method.empty()) return failure("missing method");
  if (!object->has_method(godot::StringName(method.c_str()))) return failure("method not found: " + method);
  godot::Array call_args;
  const util::JsonValue *items = args.Find("args");
  if (items != nullptr && items->IsArray()) {
    for (const util::JsonValue &item : items->GetArray()) call_args.append(VariantJson::deserialize(item));
  }
  godot::Variant result = object->callv(godot::StringName(method.c_str()), call_args);
  util::JsonValue out(util::JsonValue::object_tag);
  out["result"] = VariantJson::serialize(result);
  return out;
}

util::JsonValue handle_list(const util::JsonValue &args) {
  util::JsonValue error;
  godot::Object *object = resolve_object(args, error);
  if (object == nullptr) return error;
  Args checked(args, {});
  const std::string what = checked.get_string("what", "properties");
  godot::TypedArray<godot::Dictionary> source;
  if (what == "methods") source = object->get_method_list();
  else if (what == "signals") source = object->get_signal_list();
  else source = object->get_property_list();
  godot::Array values;
  for (int i = 0; i < source.size(); ++i) values.append(source[i]);
  util::JsonValue out(util::JsonValue::object_tag);
  out["entries"] = VariantJson::serialize(values);
  return out;
}

} // namespace api_ops
} // namespace godot_autopilot
