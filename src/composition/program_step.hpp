#pragma once

#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "composition/action_protocol.hpp"
#include "util/json_value.hpp"

namespace game_develop_autopilot::composition::program {

using Json = util::JsonValue;

struct MemoryBinding {
  std::string as_name;
  std::string from;
};

struct ProgramRoot {
  int v = 1;
  std::string backend;
  std::vector<Json> steps;
  std::vector<MemoryBinding> memory;
};

struct ProgramStep {
  std::string action;
  std::string dimension;
  std::string target;
  Json args{Json::object_tag};
  bool confirm = false;
  std::string as_name;
  std::vector<std::string> flags;
  std::string backend;
};

inline bool valid_token(std::string_view text, std::size_t max_length) {
  if (text.empty() || text.size() > max_length) return false;
  for (const char ch : text) {
    const bool ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                    (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
    if (!ok) return false;
  }
  return true;
}

inline bool valid_alias(std::string_view text) { return valid_token(text, 64); }

inline bool valid_flag(std::string_view text) { return valid_token(text, 32); }

inline int parse_step(const Json &node, const std::string &root_backend,
                      ProgramStep &out, std::string &error) {
  static const std::set<std::string_view> allowed = {
      "action", "dimension", "target", "args", "confirm", "as", "flags", "backend"};
  out = ProgramStep{};
  if (!actions::check_allowed_fields(node, allowed, error)) return 23;
  std::string action;
  if (!actions::required_string(node, "action", 64, action, error)) return 23;
  if (action.find('\0') != std::string::npos) {
    error = "invalid action field";
    return 23;
  }
  out.action = action;
  if (const Json *dimension = node.Find("dimension")) {
    if (!dimension->IsString() || dimension->GetString().empty() ||
        dimension->GetString().size() > 64 ||
        dimension->GetString().find('\0') != std::string::npos) {
      error = "invalid dimension field";
      return 23;
    }
    out.dimension = dimension->GetString();
  }
  if (const Json *target = node.Find("target")) {
    if (!target->IsString() || target->GetString().size() > 1024 ||
        target->GetString().find('\0') != std::string::npos) {
      error = "invalid target field";
      return 23;
    }
    out.target = target->GetString();
  }
  if (const Json *args = node.Find("args")) {
    if (!args->IsObject()) {
      error = "args must be an object";
      return 23;
    }
    out.args = *args;
  }
  if (const Json *confirm = node.Find("confirm")) {
    if (!confirm->IsBool()) {
      error = "confirm must be boolean";
      return 23;
    }
    out.confirm = confirm->GetBool();
  }
  if (const Json *alias = node.Find("as")) {
    if (!alias->IsString() || !valid_alias(alias->GetString())) {
      error = "invalid as alias";
      return 23;
    }
    out.as_name = alias->GetString();
  }
  if (const Json *flags = node.Find("flags")) {
    if (!flags->IsArray()) {
      error = "flags must be an array";
      return 23;
    }
    for (const Json &flag : flags->GetArray()) {
      if (!flag.IsString() || !valid_flag(flag.GetString())) {
        error = "invalid flag";
        return 23;
      }
      out.flags.push_back(flag.GetString());
    }
  }
  if (const Json *backend = node.Find("backend")) {
    if (!backend->IsString() || backend->GetString().empty() ||
        backend->GetString().size() > 64) {
      error = "invalid backend field";
      return 23;
    }
    if (backend->GetString() != root_backend) {
      error = "step backend does not match program backend";
      return 24;
    }
    out.backend = backend->GetString();
  }
  return 0;
}

inline int parse_program_root(const Json &root, ProgramRoot &out, std::string &error) {
  static const std::set<std::string_view> allowed = {"v", "backend", "steps", "memory"};
  out = ProgramRoot{};
  if (!actions::check_allowed_fields(root, allowed, error)) return 23;
  const Json *version = root.Find("v");
  if (version == nullptr || !version->IsInt() || version->GetInt() != 1) {
    error = "program v must be 1";
    return 23;
  }
  out.v = 1;
  if (!actions::required_string(root, "backend", 64, out.backend, error)) return 23;
  const Json *steps = root.Find("steps");
  if (steps == nullptr || !steps->IsArray() || steps->GetArray().empty() ||
      steps->GetArray().size() > 1024) {
    error = "program requires 1..1024 steps";
    return 23;
  }
  std::set<std::string> aliases;
  if (const Json *memory = root.Find("memory")) {
    if (!memory->IsArray()) {
      error = "memory must be an array";
      return 23;
    }
    for (const Json &entry : memory->GetArray()) {
      static const std::set<std::string_view> memory_allowed = {"as", "from"};
      if (!actions::check_allowed_fields(entry, memory_allowed, error)) return 23;
      MemoryBinding binding;
      if (!actions::required_string(entry, "as", 64, binding.as_name, error) ||
          !valid_alias(binding.as_name) ||
          !actions::required_string(entry, "from", 64, binding.from, error) ||
          !valid_alias(binding.from)) {
        error = "invalid memory binding";
        return 23;
      }
      if (!aliases.insert(binding.as_name).second) {
        error = "duplicate alias: " + binding.as_name;
        return 23;
      }
      out.memory.push_back(std::move(binding));
    }
  }
  out.steps.reserve(steps->GetArray().size());
  for (const Json &step : steps->GetArray()) {
    ProgramStep parsed;
    const int code = parse_step(step, out.backend, parsed, error);
    if (code != 0) return code;
    if (!parsed.as_name.empty() && !aliases.insert(parsed.as_name).second) {
      error = "duplicate alias: " + parsed.as_name;
      return 23;
    }
    out.steps.push_back(step);
  }
  return 0;
}

struct ParsedProgram {
  ProgramRoot root;
  std::vector<ProgramStep> steps;
};

inline int parse_program(const Json &root, ParsedProgram &out, std::string &error) {
  const int code = parse_program_root(root, out.root, error);
  if (code != 0) return code;
  out.steps.reserve(out.root.steps.size());
  for (const Json &step : out.root.steps) {
    ProgramStep parsed;
    const int step_code = parse_step(step, out.root.backend, parsed, error);
    if (step_code != 0) return step_code;
    out.steps.push_back(std::move(parsed));
  }
  return 0;
}

} // namespace game_develop_autopilot::composition::program
