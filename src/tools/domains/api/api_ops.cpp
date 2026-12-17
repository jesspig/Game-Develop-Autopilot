#include "tools/domains/api/api_ops.hpp"

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <vector>

#include "tools/base/tool_args.hpp"
#include "util/json_value.hpp"
#include "util/tool_outcome.hpp"
#include "util/variant_json.hpp"
#include "tools/domains/debugger/debugger_ops.hpp"

namespace game_develop_autopilot {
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
    if (path.empty()) { error["error"] = util::JsonValue("empty scene path in locator"); return nullptr; }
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
         text.find("Invalid argument") != std::string::npos ||
         text.find("argument count") != std::string::npos ||
         text.find("Nonexistent function") != std::string::npos ||
         text.find("Invalid call") != std::string::npos ||
         text.find(method) != std::string::npos;
}

bool named_entry_exists(const godot::TypedArray<godot::Dictionary> &entries,
                        const std::string &name) {
  const godot::StringName target(godot::String::utf8(name.c_str()));
  for (int i = 0; i < entries.size(); ++i) {
    godot::Dictionary entry = entries[i];
    if (entry.has("name") && entry["name"].operator godot::StringName() == target) return true;
  }
  return false;
}

bool find_named_entry(const godot::TypedArray<godot::Dictionary> &entries,
                      const std::string &name, godot::Dictionary &out) {
  const godot::StringName target(godot::String::utf8(name.c_str()));
  for (int i = 0; i < entries.size(); ++i) {
    godot::Dictionary entry = entries[i];
    if (entry.has("name") && entry["name"].operator godot::StringName() == target) {
      out = entry;
      return true;
    }
  }
  return false;
}

bool object_has_property(godot::Object *object, const std::string &property) {
  return named_entry_exists(object->get_property_list(), property);
}

std::string property_type_hint(godot::Object *object, const std::string &property) {
  godot::Dictionary entry;
  if (!find_named_entry(object->get_property_list(), property, entry) || !entry.has("type")) {
    return std::string();
  }
  const godot::Variant::Type type =
      static_cast<godot::Variant::Type>(static_cast<int>(entry["type"]));
  switch (type) {
    case godot::Variant::OBJECT:
    case godot::Variant::ARRAY:
    case godot::Variant::DICTIONARY:
    case godot::Variant::CALLABLE:
    case godot::Variant::SIGNAL:
    case godot::Variant::RID:
    case godot::Variant::NIL:
      return std::string();
    default:
      break;
  }
  return std::string(godot::Variant::get_type_name(type).utf8().ptr());
}

bool object_has_signal(godot::Object *object, const std::string &signal) {
  return named_entry_exists(object->get_signal_list(), signal);
}

std::string property_base_name(const std::string &name) {
  const std::size_t cut = name.find_first_of(":.");
  return cut == std::string::npos ? name : name.substr(0, cut);
}

std::string first_string_arg(const util::JsonValue &args) {
  const util::JsonValue *items = args.Find("args");
  if (items == nullptr || !items->IsArray() || items->GetArray().empty()) return std::string();
  const util::JsonValue &first = items->GetArray().front();
  return first.IsString() ? first.GetString() : std::string();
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
  const std::string first_arg = first_string_arg(args);
  if (method == "get" || method == "set" || method == "set_indexed") {
    if (first_arg.empty()) return failure("missing property name");
    if (!object_has_property(object, property_base_name(first_arg))) {
      return failure("property not found: " + first_arg);
    }
  }
  if (method == "emit_signal") {
    if (first_arg.empty()) return failure("missing signal name");
    if (!object_has_signal(object, first_arg)) return failure("signal not found: " + first_arg);
  }
  const std::string type_hint = checked.get_string("type_hint", "");
  const std::string property_hint =
      method == "set" && !first_arg.empty()
          ? property_type_hint(object, property_base_name(first_arg))
          : std::string();
  godot::Array call_args;
  const size_t error_snapshot = debugger_ops::capture_log_count();
  const util::JsonValue *items = args.Find("args");
  if (items != nullptr && items->IsArray()) {
    const auto &elements = items->GetArray();
    for (int i = 0; i < static_cast<int>(elements.size()); ++i) {
      util::JsonValue element = elements[i];
      if (method == "set_indexed" && i == 0 && element.IsString()) {
        std::string property = element.GetString();
        for (char &ch : property) {
          if (ch == '.') ch = ':';
        }
        element = util::JsonValue(property);
      }
      const bool hinted = !type_hint.empty() && i + 1 == static_cast<int>(elements.size());
      const bool property_hinted = type_hint.empty() && !property_hint.empty() && i == 1;
      call_args.append(hinted ? VariantJson::deserialize(element, type_hint)
                       : property_hinted ? VariantJson::deserialize(element, property_hint)
                                           : VariantJson::deserialize(element));
    }
  }
  std::vector<godot::Variant> argv;
  for (int i = 0; i < call_args.size(); ++i) argv.push_back(call_args[i]);
  godot::Dictionary method_entry;
  bool have_method_entry = false;
  {
    const godot::StringName target_name(godot::String::utf8(method.c_str()));
    godot::TypedArray<godot::Dictionary> methods = object->get_method_list();
    for (int i = 0; i < methods.size(); ++i) {
      godot::Dictionary entry = methods[i];
      if (entry.has("name") && entry["name"].operator godot::StringName() == target_name) {
        method_entry = entry;
        have_method_entry = true;
        break;
      }
    }
  }
  if (have_method_entry && method_entry.has("args")) {
    const godot::Array params = method_entry["args"];
    int defaults = 0;
    if (method_entry.has("default_args")) {
      defaults = method_entry["default_args"].operator godot::Array().size();
    }
    const int provided = static_cast<int>(argv.size());
    if (provided > params.size() || provided < params.size() - defaults) {
      return failure("argument count mismatch for " + method + ": expected " +
                     std::to_string(params.size() - defaults) + ".." +
                     std::to_string(params.size()) + ", got " + std::to_string(provided));
    }
    for (int i = 0; i < provided; ++i) {
      const godot::Dictionary param = params[i];
      if (!param.has("type")) continue;
      const godot::Variant::Type expected =
          static_cast<godot::Variant::Type>(static_cast<int>(param["type"]));
      if (expected == godot::Variant::NIL || expected == godot::Variant::STRING ||
          expected == godot::Variant::STRING_NAME || expected == godot::Variant::NODE_PATH) {
        continue;
      }
      if (argv[i].get_type() == godot::Variant::STRING) {
        return failure("argument type mismatch at argument " + std::to_string(i) + " for " +
                       method + ": expected " +
                       std::string(godot::Variant::get_type_name(expected).utf8().ptr()) +
                       ", got string");
      }
    }
  }
  std::vector<const godot::Variant*> argptrs;
  for (const godot::Variant& value : argv) argptrs.push_back(&value);
  godot::Variant result;
  GDExtensionCallError call_error{};
  godot::Variant(static_cast<godot::Object*>(object))
      .callp(godot::StringName(method.c_str()), argptrs.data(), static_cast<int>(argptrs.size()),
             result, call_error);
  if (call_error.error != GDEXTENSION_CALL_OK) {
    return failure("engine error during call to " + method + ": call error " +
                   std::to_string(static_cast<int>(call_error.error)) + " at argument " +
                   std::to_string(call_error.argument));
  }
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
  if (what != "methods" && what != "signals" && what != "properties") {
    return failure("unsupported what: " + what + " (expected properties, methods or signals)");
  }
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
} // namespace game_develop_autopilot
