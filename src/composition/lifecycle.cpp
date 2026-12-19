#include "composition/lifecycle.hpp"

#include "composition/lifecycle_compensation.hpp"
#include "util/project_path.hpp"
#include "util/scene_path.hpp"

#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/editor_undo_redo_manager.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/undo_redo.hpp>
#include <godot_cpp/core/object.hpp>

#include <utility>
#include <vector>
#include <cstdint>

namespace game_develop_autopilot::composition {
namespace lifecycle_detail {

using Json = util::JsonValue;
using godot::EditorInterface;
using godot::EditorUndoRedoManager;
using godot::Node;
using godot::String;
using util::to_std;

Json failure(const std::string &error) {
  return Json::Object{{"ok", false}, {"error", error}};
}

Json success(Json value) {
  Json result(Json::object_tag);
  result["ok"] = true;
  result["value"] = std::move(value);
  return result;
}

std::string text(const Json &args, const char *key, const std::string &fallback = {}) {
  const Json *field = args.Find(key);
  if (!field) return fallback;
  if (!field->IsString() || field->GetString().find('\0') != std::string::npos) return {};
  return field->GetString();
}

Node *resolve(Node *root, const std::string &path) {
  if (path == ".") return root;
  if (path.empty() || path.find_first_of(":%\\") != std::string::npos ||
      path.find("..") != std::string::npos || path.find("//") != std::string::npos)
    return nullptr;
  Node *node = util::resolve_scene_node(path, root);
  return node && !node->is_queued_for_deletion() ? node : nullptr;
}

Json describe(Node *root, Node *node) {
  return Json::Object{{"object_id", std::to_string(node->get_instance_id())},
                      {"class", to_std(node->get_class())},
                      {"name", to_std(node->get_name())},
                      {"path", to_std(root->get_path_to(node))}};
}

Json create(EditorInterface *editor, Node *root, const std::string &type, const Json &args) {
  auto *classes = godot::ClassDBSingleton::get_singleton();
  const godot::StringName cls(String::utf8(type.c_str()));
  if (!classes || !classes->class_exists(cls) ||
      classes->class_get_api_type(cls) != godot::ClassDBSingleton::API_CORE ||
      !classes->is_parent_class(cls, "Node") || !classes->can_instantiate(cls))
    return failure("create requires an instantiable runtime Node class");

  const String name = String::utf8(text(args, "name", type).c_str());
  if (name.is_empty() || name.strip_edges() != name || name.validate_node_name() != name)
    return failure("invalid node name");
  if (!root && args.Contains("parent")) return failure("omit parent to create the scene root");
  const Json *binding = args.Find("parent");
  const bool bound = binding && binding->IsObject();
  const auto path = bound ? text(*binding, "path") : text(args, "parent", ".");
  auto *parent = root ? resolve(root, path) : nullptr;
  auto *manager = editor->get_editor_undo_redo();
  if (root) {
    if (!parent || (parent != root && parent->get_owner() != root))
      return failure("parent must belong to the edited scene");
    if (bound && text(*binding, "object_id") != std::to_string(parent->get_instance_id()))
      return failure("parent binding no longer matches the edited scene");
    if (parent->has_node(godot::NodePath(name))) return failure("node name already exists");
    if (!manager || manager->is_committing_action()) return failure("undo history unavailable");
  }

  godot::Variant instance = classes->instantiate(cls);
  auto *node = godot::Object::cast_to<Node>(instance);
  if (!node) return failure("could not instantiate node");
  node->set_name(name);
  const auto id = node->get_instance_id();
  if (!root) {
    editor->add_root_node(node);
    root = editor->get_edited_scene_root();
    if (root != node) {
      if (godot::ObjectDB::get_instance(id) == node && !node->get_parent()) node->queue_free();
      return failure("editor did not accept the scene root");
    }
  } else {
    manager->create_action("Create " + name, godot::UndoRedo::MERGE_DISABLE, root);
    manager->add_do_method(parent, "add_child", node);
    manager->add_do_method(node, "set_owner", root);
    manager->add_do_reference(node);
    manager->add_undo_method(parent, "remove_child", node);
    const int history_id = manager->get_object_history_id(root);
    auto *history = manager->get_history_undo_redo(history_id);
    const uint64_t version_before = history ? history->get_version() : 0;
    manager->commit_action();
    const uint64_t version_after = history ? history->get_version() : 0;
    const bool node_alive = godot::ObjectDB::get_instance(id) == node;
    if (!node_alive || editor->get_edited_scene_root() != root ||
        (node_alive &&
         (node->get_parent() != parent || node->get_owner() != root))) {
      const bool committed =
          lifecycle_compensation::action_committed(version_before, version_after);
      if (committed && history)
        history->undo();
      const bool alive_after = godot::ObjectDB::get_instance(id) == node;
      const auto plan = lifecycle_compensation::plan_create_compensation(
          committed, alive_after, alive_after && node->get_parent() != nullptr);
      if (plan.detach_from_parent) {
        Node *current_parent = node->get_parent();
        if (current_parent)
          current_parent->remove_child(node);
      }
      if (plan.queue_free && !node->is_queued_for_deletion())
        node->queue_free();
      return failure("editor did not attach and own the node");
    }
  }
  return success(describe(root, node));
}

Json remove_node(EditorUndoRedoManager *manager, Node *root, Node *node) {
  if (node == root || node->get_owner() != root)
    return failure("delete requires a non-root node owned by the edited scene");
  Node *parent = node->get_parent();
  bool visible = false;
  for (int i = 0, count = parent->get_child_count(); i < count; ++i) {
    if (parent->get_child(i) == node) {
      visible = true;
      break;
    }
  }
  if (!visible) return failure("cannot delete an internal node");
  Json removed = describe(root, node);
  const int index = node->get_index();
  const auto parent_id = parent->get_instance_id();
  std::vector<Node *> subtree{node};
  for (size_t i = 0; i < subtree.size(); ++i) {
    Node *current = subtree[i];
    const int count = current->get_child_count(true);
    for (int j = 0; j < count; ++j) subtree.push_back(current->get_child(j, true));
  }
  std::vector<std::pair<Node *, Node *>> owners;
  manager->create_action("Delete " + String(node->get_name()), godot::UndoRedo::MERGE_DISABLE, root);
  manager->add_do_method(parent, "remove_child", node);
  manager->add_undo_method(parent, "add_child", node);
  manager->add_undo_method(parent, "move_child", node, index);
  for (Node *child : subtree) {
    Node *owner = child->get_owner();
    if (owner && owner->is_ancestor_of(node)) {
      owners.emplace_back(child, owner);
      manager->add_undo_method(child, "set_owner", owner);
    }
  }
  manager->add_undo_reference(node);
  const auto id = node->get_instance_id();
  const int history_id = manager->get_object_history_id(root);
  auto *history = manager->get_history_undo_redo(history_id);
  const uint64_t version_before = history ? history->get_version() : 0;
  manager->commit_action();
  const uint64_t version_after = history ? history->get_version() : 0;
  if (godot::ObjectDB::get_instance(id) != node || node->get_parent()) {
    const bool committed =
        lifecycle_compensation::action_committed(version_before, version_after);
    bool restored_by_undo = false;
    if (committed && history && history->undo()) {
      restored_by_undo = godot::ObjectDB::get_instance(id) == node &&
                         node->get_parent() == parent &&
                         node->get_index() == index;
    }
    const bool node_alive = godot::ObjectDB::get_instance(id) == node;
    const auto plan = lifecycle_compensation::plan_delete_compensation(
        committed, restored_by_undo, node_alive);
    if (plan.restore_scene && !node->is_queued_for_deletion()) {
      auto *live_parent = godot::ObjectDB::get_instance(parent_id);
      if (live_parent == parent) {
        if (node->get_parent() != parent) {
          Node *current_parent = node->get_parent();
          if (current_parent)
            current_parent->remove_child(node);
          parent->add_child(node);
        }
        if (node->get_index() != index)
          parent->move_child(node, index);
        for (const auto &entry : owners) {
          if (godot::ObjectDB::get_instance(entry.first->get_instance_id()) ==
              entry.first)
            entry.first->set_owner(entry.second);
        }
      }
    }
    return failure("editor did not detach the node for undo");
  }
  return success(std::move(removed));
}

Json transaction(EditorUndoRedoManager *manager, Node *root, const Json &args) {
  const auto action = text(args, "action", "status");
  if (action != "undo" && action != "redo" && action != "status")
    return failure("txn action must be status, undo or redo");
  const int id = manager->get_object_history_id(root);
  if (id <= 0) return failure("no local scene history");
  auto *history = manager->get_history_undo_redo(id);
  if (action == "undo" && (!history || !history->has_undo() || !history->undo()))
    return failure("cannot undo in this scene");
  if (action == "redo" && (!history || !history->has_redo() || !history->redo()))
    return failure("cannot redo in this scene");
  return success(Json::Object{{"action", action}, {"has_undo", history && history->has_undo()},
                              {"has_redo", history && history->has_redo()}});
}

Json tree(Node *root, Node *start, const Json &args) {
  const auto *depth = args.Find("max_depth");
  const auto *limit = args.Find("max_nodes");
  if (depth && (!depth->IsInt() || depth->GetInt() < 0 || depth->GetInt() > 1024))
    return failure("max_depth must be in 0..1024");
  if (limit && (!limit->IsInt() || limit->GetInt() < 1 || limit->GetInt() > 10000))
    return failure("max_nodes must be in 1..10000");
  const auto max_depth = depth ? depth->GetInt() : 64;
  const size_t max_nodes = limit ? static_cast<size_t>(limit->GetInt()) : 1000;
  std::vector<std::pair<Node *, int>> pending{{start, 0}};
  Json result(Json::object_tag);
  Json nodes(Json::array_tag);
  bool truncated = false;
  for (size_t i = 0; i < pending.size(); ++i) {
    const auto [node, level] = pending[i];
    Json record = describe(root, node);
    record["depth"] = level;
    nodes.PushBack(std::move(record));
    const int count = node->get_child_count();
    for (int j = 0; j < count; ++j) {
      if (level >= max_depth || pending.size() >= max_nodes) {
        truncated = true;
        break;
      }
      pending.emplace_back(node->get_child(j), level + 1);
    }
  }
  result["nodes"] = std::move(nodes);
  result["truncated"] = truncated;
  return success(std::move(result));
}

util::ProjectPath project_file(const std::string &path) {
  if (path.rfind("res://", 0) != 0 || path.find_first_of(":\\", 6) != std::string::npos)
    return {{}, "expected a res:// project file"};
  auto normalized = util::normalize_project_path(path, false, false);
  if (normalized.valid() && normalized.value != path)
    return {{}, "expected a normalized project path"};
  return normalized;
}

Json resource(const std::string &target) {
  const auto path = project_file(target);
  if (!path.valid()) return failure(path.error);
  auto *loader = godot::ResourceLoader::get_singleton();
  const String file = String::utf8(path.value.c_str());
  if (!loader || !loader->exists(file)) return failure("resource not found");
  auto loaded = loader->load(file);
  if (loaded.is_null()) return failure("resource load failed");
  return success(Json::Object{{"path", target}, {"class", to_std(loaded->get_class())},
                              {"name", to_std(loaded->get_name())}});
}

Json save(EditorInterface *editor, Node *root, const std::string &target, const Json &args) {
  const auto current = root->get_scene_file_path();
  const bool explicit_file = target.rfind("res://", 0) == 0;
  if (explicit_file && args.Contains("path")) return failure("provide only one save path");
  if (!explicit_file && resolve(root, target) != root) return failure("save requires the scene root");
  const auto path = project_file(explicit_file ? target : text(args, "path", to_std(current)));
  if (!path.valid()) return failure(path.error);
  const String file = String::utf8(path.value.c_str());
  if (file.get_extension() != "tscn" && file.get_extension() != "scn")
    return failure("save requires a .tscn or .scn file");
  if (current == file) {
    if (editor->save_scene() != godot::OK) return failure("could not save the edited scene");
  } else {
    if (godot::FileAccess::file_exists(file) || editor->get_open_scenes().has(file))
      return failure("cannot overwrite another scene");
    editor->save_scene_as(file, false);
  }
  if (editor->get_edited_scene_root() != root || root->get_scene_file_path() != file ||
      !godot::FileAccess::file_exists(file) || editor->get_unsaved_scenes().has(file))
    return failure("editor did not persist the scene");
  return success(Json::Object{{"path", path.value}, {"disk_persisted", true}});
}

Json dispatch(const Json &step) {
  const auto verb = text(step, "verb");
  const auto *ref = step.Find("ref");
  if (!ref) return failure("missing ref");
  const auto dimension = text(*ref, "dimension");
  const auto target = text(*ref, "value");
  if (target.empty()) return failure("missing ref value");
  const Json empty(Json::object_tag);
  const auto *payload = step.Find("call_args");
  if (payload && !payload->IsNull() && !payload->IsObject() &&
      !(payload->IsArray() && payload->Empty())) return failure("expected object arguments");
  const Json &args = payload && payload->IsObject() ? *payload : empty;
  for (const auto &entry : args.GetObject()) {
    const auto &key = entry.first;
    if ((verb == "tree" && (key == "max_depth" || key == "max_nodes")) ||
        (verb == "create" && (key == "name" || key == "parent")) ||
        (verb == "save" && key == "path") || (verb == "txn" && key == "action")) continue;
    return failure("unsupported lifecycle argument");
  }
  if (verb == "resource" && dimension == "resource") return resource(target);
  auto *editor = EditorInterface::get_singleton();
  if (!editor) return failure("editor not available");
  Node *root = editor->get_edited_scene_root();
  if (verb == "create" && dimension == "class") return create(editor, root, target, args);
  if (dimension != "scene") return failure("expected a scene reference");
  if (!root) return failure("no edited scene");
  if (verb == "save") return save(editor, root, target, args);
  Node *node = resolve(root, target);
  if (!node) return failure("scene node not found");
  if (verb == "tree") return tree(root, node, args);
  auto *manager = editor->get_editor_undo_redo();
  if (!manager || manager->is_committing_action()) return failure("undo history unavailable");
  if (verb == "delete") return remove_node(manager, root, node);
  if (verb == "txn" && node == root) return transaction(manager, root, args);
  return failure("expected a lifecycle operation or txn on the scene root");
}

}

util::JsonValue lifecycle(const util::JsonValue &step) {
  return lifecycle_detail::dispatch(step);
}

}
