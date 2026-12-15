#include "tools/domains/api/api_ops.hpp"

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "tools/base/tool_args.hpp"
#include "util/json_value.hpp"
#include "util/tool_outcome.hpp"
#include "util/variant_json.hpp"
#include "tools/domains/debugger/debugger_ops.hpp"

namespace godot_autopilot {
namespace api_ops {
namespace {

godot::Object *resolve_object(const util::JsonValue &args, util::JsonValue &error) {
  error = util::JsonValue(util::JsonValue::object_tag);
  Args checked(args, {});
  const std::string locator = checked.get_string("locator", "");
  godot::Engine *engine = nullptr;
  if (godot::gdextension_interface::get_proc_address != nullptr) engine = godot::Engine::get_singleton();
  if (locator.rfind("scene:", 0) == 0) {
    if (engine == nullptr) { error["error"] = util::JsonValue("engine singleton unavailable"); return nullptr; }
    const std::string path = locator.substr(6);
    godot::SceneTree *tree = godot::Object::cast_to<godot::SceneTree>(engine->get_main_loop());
    godot::Node *root = tree != nullptr ? tree->get_edited_scene_root() : nullptr;
    if (root == nullptr) { error["error"] = util::JsonValue("no edited scene root"); return nullptr; }
    godot::Node *node = root->get_node_or_null(godot::NodePath(path.c_str()));
    if (node == nullptr) { error["error"] = util::JsonValue("node not found: " + path); return nullptr; }
    return node;
  }
  if (locator.rfind("singleton:", 0) == 0) {
    if (engine == nullptr) { error["error"] = util::JsonValue("engine singleton unavailable"); return nullptr; }
    const std::string name = locator.substr(10);
    godot::Object *object = engine->get_singleton(godot::StringName(name.c_str()));
    if (object == nullptr) { error["error"] = util::JsonValue("singleton not found: " + name); return nullptr; }
    return object;
  }
  error["error"] = util::JsonValue("unsupported locator: " + locator);
  return nullptr;
}

util::JsonValue failure(const std::string &message) {
  util::JsonValue out(util::JsonValue::object_tag);
  out["error"] = util::JsonValue(message);
  return out;
}

bool call_error_relevant(const std::string &text, const std::string &method) {
  return text.find("callv") != std::string::npos ||
         text.find("Cannot convert") != std::string::npos ||
         text.find("Cannot connect") != std::string::npos ||
         text.find(method) != std::string::npos;
}

std::string first_line_of(const std::string &text) {
  const size_t pos = text.find('\n');
  std::string line = pos == std::string::npos ? text : text.substr(0, pos);
  return line.size() > 300 ? line.substr(0, 300) : line;
}

} // namespace

util::JsonValue handle_call(const util::JsonValue &args) {
  util::JsonValue error(util::JsonValue::object_tag);
  godot::Object *object = resolve_object(args, error);
  if (object == nullptr) return error;
  Args checked(args, {});
  const std::string method = checked.get_string("method", "");
  if (method.empty()) return failure("missing method");
  if (!object->has_method(godot::StringName(method.c_str()))) return failure("method not found: " + method);
  const std::string type_hint = checked.get_string("type_hint", "");
  godot::Array call_args;
  const size_t error_snapshot = debugger_ops::capture_log_count();
  const util::JsonValue *items = args.Find("args");
  if (items != nullptr && items->IsArray()) {
    const auto &elements = items->GetArray();
    for (int i = 0; i < static_cast<int>(elements.size()); ++i) {
      const bool hinted = !type_hint.empty() && i + 1 == static_cast<int>(elements.size());
      call_args.append(hinted ? VariantJson::deserialize(elements[i], type_hint)
                              : VariantJson::deserialize(elements[i]));
    }
  }
  godot::Variant result = object->callv(godot::StringName(method.c_str()), call_args);
  const std::string new_errors = debugger_ops::capture_new_error_text(error_snapshot);
  if (call_error_relevant(new_errors, method)) {
    return failure("engine error during call to " + method + ": " + first_line_of(new_errors));
  }
  util::JsonValue out(util::JsonValue::object_tag);
  out["result"] = VariantJson::serialize(result);
  return out;
}

util::JsonValue handle_list(const util::JsonValue &args) {
  util::JsonValue error(util::JsonValue::object_tag);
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
