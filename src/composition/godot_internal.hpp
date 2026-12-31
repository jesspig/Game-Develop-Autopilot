#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>

namespace game_develop_autopilot::composition::godot_internal {

using Names = std::initializer_list<std::string_view>;

inline constexpr Names local_debug_operations = {"session", "log", "breakpoints"};
inline constexpr Names runtime_operations = {
    "ping", "status", "eval", "input", "input_wait",
    "input_sequence", "input_status", "ui_elements", "capture", "get_errors",
    "get_output", "get_tree", "eval_assert", "sample", "collect_evidence",
    "validate_ui_layout", "scene_tree", "tween_create", "tween_control", "tween_list",
};
inline constexpr Names managed_kinds = {"properties", "methods", "signals"};
inline constexpr Names list_kinds = {"properties", "methods", "signals", "constants", "enums", "inheriters", "class"};
inline constexpr std::size_t managed_arg_limit = 16;

inline constexpr bool contains(Names names, std::string_view value) {
  for (auto name : names) if (name == value) return true;
  return false;
}

template <typename Number>
inline bool valid_id(std::string_view id, Number minimum) {
  if (id.empty() || id.front() < '0' || id.front() > '9') return false;
  Number number = 0;
  const auto end = id.data() + id.size();
  const auto result = std::from_chars(id.data(), end, number);
  return result.ec == std::errc{} && result.ptr == end && number >= minimum;
}

inline bool valid_object_id(std::string_view id) {
  return valid_id<std::uint64_t>(id, 1);
}

}
