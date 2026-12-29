#include "composition/scripting.hpp"

#include "core/config.hpp"
#include "core/editor_readiness.hpp"
#include "core/export_guard.hpp"
#include "core/path_util.hpp"
#include "runtime/debugger_ops.hpp"
#include "util/api_host_context.hpp"
#include "util/gdscript_wrap.hpp"
#include "util/project_path.hpp"
#include "util/scene_path.hpp"
#include "util/variant_json.hpp"

#include <godot_cpp/classes/editor_file_system.hpp>
#include <godot_cpp/classes/gd_script.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/object.hpp>

#include <filesystem>
#include <fstream>
#include <utility>

namespace game_develop_autopilot::composition {
namespace scripting_detail {

using Json = util::JsonValue;
using godot::Node;
using godot::String;

Json failure(const std::string &error) {
  return Json::Object{{"ok", false}, {"error", error}};
}

Json success(Json value) {
  Json result(Json::object_tag);
  result["ok"] = true;
  result["value"] = std::move(value);
  return result;
}

bool valid_text(const std::string &text) {
  return text.find('\0') == std::string::npos && Json::SanitizeUtf8(text) == text;
}

Json file(const std::string &path, const Json &args) {
  const auto *action = args.Find("action");
  const auto *content = args.Find("content");
  if (action && (!action->IsString() ||
                 (action->GetString() != "read" && action->GetString() != "write")))
    return failure("file action must be read or write");
  const bool write = action && action->GetString() == "write";
  if (write && (!content || !content->IsString() ||
                content->GetString().size() > GDA_SCAN_MAX_FILE_BYTES ||
                !valid_text(content->GetString())))
    return failure("write requires UTF-8 text content within the file size limit");
  if (args.Size() != static_cast<size_t>(action != nullptr) + static_cast<size_t>(write))
    return failure("unexpected file argument");
  if (path.rfind("res://", 0) != 0 || path.find_first_of(":\\", 6) != std::string::npos)
    return failure("file requires a res:// path");
  const auto checked = util::normalize_project_path(path, false, false);
  if (!checked.valid()) return failure(checked.error);
  std::string absolute;
  if (checked.value != path || !util::project_path_globalize(path, absolute))
    return failure("file requires a normalized project path");
  const auto target = to_fs_path(absolute);
  std::error_code ec;
  const auto root = std::filesystem::canonical(to_fs_path(util::current_project_root_path()), ec);
  if (ec) return failure("cannot resolve project root");
  const auto parent = std::filesystem::canonical(target.parent_path(), ec);
  if (ec)
    return failure("cannot resolve project directory");
  const auto relative = parent.lexically_relative(root);
  if (relative.empty() || *relative.begin() == "..")
    return failure("file resolves outside the project");
  const auto status = std::filesystem::symlink_status(target, ec);
  if (ec && ec != std::errc::no_such_file_or_directory)
    return failure("cannot inspect project file");
  if (!std::filesystem::is_regular_file(status) &&
      !(write && status.type() == std::filesystem::file_type::not_found))
    return failure("expected a regular project file");
  if (write) {
    if (is_import_in_progress()) return failure("editor is scanning or importing resources");
    if (!write_file_atomically(absolute, content->GetString()))
      return failure("could not replace project file");
  }
  std::ifstream input(target, std::ios::binary | std::ios::ate);
  const std::streamoff size = input.tellg();
  if (size < 0 || static_cast<uint64_t>(size) > GDA_SCAN_MAX_FILE_BYTES)
    return failure("file unreadable or exceeds the file size limit");
  std::string text(static_cast<size_t>(size), '\0');
  if (!input.seekg(0) || !input.read(text.data(), size) ||
      input.peek() != std::char_traits<char>::eof() || input.bad())
    return failure("file read failed or size changed during read");
  input.close();
  Json value(Json::object_tag);
  value["path"] = path;
  value["bytes"] = static_cast<int64_t>(size);
  if (write) {
    if (text != content->GetString()) return failure("file write verification failed");
    auto *editor = godot::EditorInterface::get_singleton();
    auto *filesystem = editor ? editor->get_resource_filesystem() : nullptr;
    if (filesystem) filesystem->update_file(String::utf8(path.c_str()));
  } else {
    if (!valid_text(text)) return failure("expected a UTF-8 text file");
    value["content"] = std::move(text);
  }
  return success(std::move(value));
}

Json watch(Node *scene, Node *node) {
  Json value(Json::object_tag);
  value["name"] = util::to_std(node->get_name());
  value["class"] = util::to_std(node->get_class());
  value["path"] = util::to_std(scene->get_path_to(node));
  value["object_id"] = std::to_string(node->get_instance_id());
  value["child_count"] = node->get_child_count();
  value["inside_tree"] = node->is_inside_tree();
  value["processing"] = node->is_processing();
  util::add_scene_info_fields(value, util::edited_scene_info());
  return success(std::move(value));
}

struct Runner {
  Node *node = memnew(Node);
  uint64_t id = node->get_instance_id();

  ~Runner() {
    if (godot::ObjectDB::get_instance(id) == node) memdelete(node);
  }
};

Json execute_code(Node *scene, Node *target, const Json &args) {
  const auto *code = args.Find("code");
  if (!code || !code->IsString() || args.Size() != 1 ||
      code->GetString().find_first_not_of(" \t\r\n") == std::string::npos ||
      !valid_text(code->GetString()))
    return failure("exec requires a nonempty code string");
  const auto &source = code->GetString();
  if (gdscript_wrap::has_unsafe_close_scene_call(source))
    return failure("close_scene is unsafe during script execution");
  auto *clock = godot::Time::get_singleton();
  if (!clock) return failure("Time unavailable");
  constexpr uint64_t timeout_ms = 5000;
  static_assert(timeout_ms <= GDA_CODE_EXEC_MAX_TIMEOUT_MS);
  const int64_t deadline = gdscript_wrap::compute_deadline_ms(
      clock->get_ticks_msec(), static_cast<int64_t>(timeout_ms));
  auto guarded = gdscript_wrap::inject_deadline_checks(source);
  if (!guarded.ok) return failure(guarded.error);
  const auto declarations = gdscript_wrap::deadline_declaration(deadline) + "\n" +
                            gdscript_wrap::timeout_sentinel_declaration() +
                            "\nvar root\nvar SceneRoot";
  auto body = gdscript_wrap::wrap_bare_body(guarded.source, "_run", declarations, false);
  if (!body.ok) return failure(body.error);
  const auto wrapped = gdscript_wrap::insert_entry_check(
      body.wrapped, "_run", gdscript_wrap::deadline_check_line());
  godot::Ref<godot::GDScript> script;
  script.instantiate();
  if (script.is_null()) return failure("cannot create GDScript");
  const auto before = debugger_ops::capture_log_count();
  script->set_source_code(String::utf8(wrapped.c_str()));
  if (script->reload() != godot::OK)
    return failure("GDScript compilation failed: " + gdscript_wrap::truncate_capture_text(
        debugger_ops::capture_new_error_text(before)));
  Runner runner;
  runner.node->set_script(godot::Variant(script));
  if (!runner.node->has_method("_run")) return failure("GDScript entry unavailable");
  runner.node->set("root", target);
  runner.node->set("SceneRoot", scene);
  if (clock->get_ticks_msec() >= deadline) return failure("GDScript execution timed out");
  const auto result = runner.node->call("_run");
  if (clock->get_ticks_msec() >= deadline ||
      (result.get_type() == godot::Variant::STRING &&
       gdscript_wrap::is_timeout_sentinel_text(util::to_std(result.operator String()))))
    return failure("GDScript execution timed out");
  const auto errors = debugger_ops::capture_new_error_text(before);
  if (!errors.empty()) return failure(gdscript_wrap::truncate_capture_text(errors));
  return success(VariantJson::serialize(result));
}

}

util::JsonValue scripting(const util::JsonValue &step) {
  using namespace scripting_detail;
  const auto *verb = step.Find("verb");
  const auto *ref = step.Find("ref");
  const auto *dimension = ref ? ref->Find("dimension") : nullptr;
  const auto *value = ref ? ref->Find("value") : nullptr;
  if (!verb || !verb->IsString() || !dimension || !dimension->IsString() ||
      !value || !value->IsString() || value->GetString().empty() || !valid_text(value->GetString()))
    return failure("invalid scripting step");
  const auto &op = verb->GetString();
  if (op != "exec" && op != "watch" && op != "file") return failure("unsupported verb");
  if (dimension->GetString() != (op == "file" ? "resource" : "scene"))
    return failure("invalid scripting target");
  const auto *confirm = step.Find("confirm");
  if (!confirm || !confirm->IsBool() || !confirm->GetBool()) return failure("confirm required");
  const auto *input = step.Find("call_args");
  if (input && !input->IsNull() && (!input->IsObject() || op == "watch"))
    return failure("invalid call_args");
  const Json empty(Json::object_tag);
  const auto &args = input && input->IsObject() ? *input : empty;
  if (!util::godot_api_available()) return failure("Godot unavailable");
  if (ExportGuard::is_exporting()) return failure("editor is exporting");
  const auto &path = value->GetString();
  if (op == "file") return file(path, args);
  if (path.find_first_of(":%\\") != std::string::npos || path.find("..") != std::string::npos ||
      path.find("//") != std::string::npos) return failure("invalid scene path");
  auto *editor = godot::EditorInterface::get_singleton();
  auto *scene = editor ? editor->get_edited_scene_root() : nullptr;
  auto *node = path == "." ? scene : util::resolve_scene_node(path, scene);
  if (!node || node->is_queued_for_deletion()) return failure("scene node unavailable");
  return op == "watch" ? watch(scene, node) : execute_code(scene, node, args);
}

}
