#pragma once

#include <initializer_list>
#include <string>

namespace game_develop_autopilot::composition::reflection_detail {

inline std::string ascii_lower(std::string text) {
  for (char &c : text) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return text;
}

inline std::string ascii_snake_case(std::string text) {
  std::string out;
  out.reserve(text.size() + 4);
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c >= 'A' && c <= 'Z') {
      const unsigned char prev =
          i > 0 ? static_cast<unsigned char>(text[i - 1]) : 0;
      const unsigned char next =
          i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0;
      const bool prev_lower_or_digit =
          (prev >= 'a' && prev <= 'z') || (prev >= '0' && prev <= '9');
      const bool prev_upper_next_lower =
          prev >= 'A' && prev <= 'Z' && next >= 'a' && next <= 'z';
      if (prev_lower_or_digit || prev_upper_next_lower) out.push_back('_');
      out.push_back(static_cast<char>(c - 'A' + 'a'));
    } else {
      out.push_back(text[i]);
    }
  }
  return out;
}

inline bool contains_text(std::initializer_list<const char *> items,
                          const std::string &value) {
  for (const char *item : items) {
    if (value == ascii_lower(item)) return true;
  }
  return false;
}

inline std::string invalid_member_name_error(const std::string &name) {
  if (name.empty() || name.front() == '_' || name.find(char(0)) != std::string::npos)
    return "invalid or internal member";
  return {};
}

inline bool is_restricted_singleton_class(const std::string &cls) {
  return contains_text({"OS", "JavaScriptBridge", "Marshalls", "ResourceLoader",
                        "ResourceSaver", "ClassDB", "ResourceUID", "IP",
                        "GDExtensionManager"}, ascii_lower(cls));
}

inline std::string member_access_error(const std::string &name, bool write) {
  const std::string normalized = ascii_snake_case(name);
  if (contains_text({"free", "queue_free", "call", "callv", "call_deferred", "call_thread_safe",
                     "call_deferred_thread_group", "set", "set_indexed", "set_deferred", "set_thread_safe",
                     "set_deferred_thread_group", "emit_signal", "emit_signal_thread_safe",
                     "emit_signal_deferred_thread_group", "set_script", "script", "set_path", "take_over_path",
                     "set_path_cache", "set_scene_file_path", "register_script_language", "unregister_script_language",
                     "set_owner", "owner", "add_child", "add_sibling", "remove_child", "reparent",
                     "replace_by", "duplicate", "duplicate_deep", "instantiate", "propagate_call",
                     "notification", "propagate_notification", "request_ready", "rpc", "rpc_id",
                     "register_singleton", "unregister_singleton", "reference", "unreference", "init_ref"}, normalized))
    return "restricted reflection member: " + name;
  if (write && contains_text({"resource_path", "scene_file_path"}, normalized))
    return "restricted path mutation";
  for (const char *part : {"save", "load", "export", "import", "to_file", "from_file", "to_disk", "capture"}) {
    if (normalized.find(ascii_lower(part)) != std::string::npos)
      return "file operations require a dedicated verb";
  }
  return {};
}

} // namespace game_develop_autopilot::composition::reflection_detail
