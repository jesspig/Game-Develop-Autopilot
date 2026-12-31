#pragma once

#include <cstdint>

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>

namespace gda::cli::spec::legacy_contract {

enum class Verb { kGet, kSet, kList, kCall, kSignal, kTree, kResource, kFile, kExec, kTxn, kWatch, kCreate, kDelete, kSave };
enum class Args { None, Array, Object };
using Names = std::initializer_list<std::string_view>;

inline constexpr Names local_debug_operations = {"session", "log", "breakpoints"};
inline constexpr Names runtime_operations = {
    "ping", "status", "eval", "input", "input_wait",
    "input_sequence", "input_status", "ui_elements", "capture", "get_errors",
    "get_output", "get_tree", "eval_assert", "sample", "collect_evidence",
    "validate_ui_layout", "scene_tree", "tween_create", "tween_control", "tween_list",
};

inline constexpr Names object_refs = {"scene", "singleton", "object-id", "resource", "group", "memory"};
inline constexpr Names writable_refs = {"scene", "singleton", "object-id", "resource", "group", "memory", "managed"};
inline constexpr std::size_t managed_arg_limit = 16;
inline constexpr Names managed_kinds = {"properties", "methods", "signals"};
inline constexpr Names list_kinds = {"properties", "methods", "signals", "constants", "enums", "inheriters", "class"};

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

struct Rule {
  Verb verb;
  std::string_view name;
  bool confirm;
  Names refs;
  Names members = {};
  bool member_required = false;
  bool value_required = false;
  Args args = Args::None;
  bool args_required = false;

  bool requires_confirmation(std::string_view dimension) const {
    return confirm || dimension == "resource" || dimension == "managed";
  }
  bool accepts_ref(std::string_view dimension) const { return contains(refs, dimension); }
  bool accepts_member(std::string_view kind) const { return contains(members, kind); }
  bool valid_target(std::string_view dimension, std::string_view target) const {
    if (dimension == "object-id") return valid_id<std::uint64_t>(target, 1);
    if (dimension == "runtime") {
      return verb == Verb::kGet ? valid_id<std::int64_t>(target, 1) : valid_id<std::int32_t>(target, 0);
    }
    return !target.empty();
  }
  bool valid_member(std::string_view dimension, std::string_view kind, std::string_view member) const {
    if (kind.empty() != member.empty()) return false;
    if (dimension == "runtime") return kind.empty();
    if (kind.empty()) return !member_required && !(verb == Verb::kGet && dimension == "managed");
    if (!accepts_member(kind)) return false;
    return kind != "what" || contains(dimension == "managed" ? managed_kinds : list_kinds, member);
  }
  bool valid_arg_count(std::string_view dimension, std::size_t count) const {
    return verb != Verb::kCall || dimension != "managed" || count <= managed_arg_limit;
  }
};

inline constexpr Rule rules[] = {
    {Verb::kGet, "get", false, {"scene", "singleton", "object-id", "resource", "group", "memory", "managed", "runtime"}, {"property"}},
    {Verb::kSet, "set", true, writable_refs, {"property"}, true, true},
    {Verb::kList, "list", false, {"scene", "singleton", "object-id", "resource", "group", "memory", "managed", "class"},
     {"what", "method", "property", "signal"}},
    {Verb::kCall, "call", true, writable_refs, {"method"}, true, false, Args::Array},
    {Verb::kSignal, "signal", true, object_refs, {"signal"}, true, false, Args::Array},
    {Verb::kTree, "tree", false, {"scene"}, {}, false, false, Args::Object},
    {Verb::kResource, "resource", true, {"resource"}},
    {Verb::kFile, "file", true, {"resource"}, {}, false, false, Args::Object},
    {Verb::kExec, "exec", true, {"scene", "runtime"}, {}, false, false, Args::Object, true},
    {Verb::kTxn, "txn", true, {"scene"}, {}, false, false, Args::Object},
    {Verb::kWatch, "watch", true, {"scene"}},
    {Verb::kCreate, "create", true, {"class"}, {}, false, false, Args::Object},
    {Verb::kDelete, "delete", true, {"scene"}},
    {Verb::kSave, "save", true, {"scene"}, {}, false, false, Args::Object},
};

inline constexpr const Rule* find_rule(std::string_view name) {
  for (const auto& rule : rules) if (rule.name == name) return &rule;
  return nullptr;
}

inline constexpr bool valid_what(std::string_view what) { return contains(list_kinds, what); }

inline bool valid_alias(std::string_view name) {
  if (name.empty() || name.size() > 64) return false;
  return name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") ==
         std::string_view::npos;
}

inline bool valid_object_id(std::string_view id) {
  return valid_id<std::uint64_t>(id, 1);
}

}
