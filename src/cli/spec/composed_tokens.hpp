#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "spec/invocation_plan.hpp"

namespace gda {
namespace cli {
namespace spec {

enum class FlagRole { Ref, Member, Value, Args, Hint, Confirm, Alias, Backend };

struct ComposedFlag {
  std::string_view name;
  FlagRole role;
  std::string_view description;

  bool accepts(const legacy_contract::Rule& rule) const;
};

inline constexpr ComposedFlag composed_flags[] = {
    {"scene", FlagRole::Ref, "Scene path relative to the edited root. Use . for the root."},
    {"managed", FlagRole::Ref, "C# reflection on an edited scene node path. Always requires --confirm."},
    {"runtime", FlagRole::Ref, "Use exec with a session ID, then get with the returned request ID to poll the result."},
    {"singleton", FlagRole::Ref, "Engine singleton name. Use * with list to enumerate."},
    {"object-id", FlagRole::Ref, "Positive decimal Godot ObjectID."},
    {"resource", FlagRole::Ref, "Project path under res://. Requires --confirm, including get and list."},
    {"group", FlagRole::Ref, "Group name for a collection of nodes."},
    {"memory", FlagRole::Ref, "Object from an earlier --as binding in this batch."},
    {"class", FlagRole::Ref, "Godot class name. Use * with list to enumerate."},
    {"method", FlagRole::Member, "Method name."},
    {"property", FlagRole::Member, "Property name."},
    {"signal", FlagRole::Member, "Signal name."},
    {"what", FlagRole::Member, "Reflection category. Defaults to properties."},
    {"value", FlagRole::Value, "JSON value. In a batch, {\"$ref\":\"NAME\"} uses an earlier result."},
    {"args", FlagRole::Args, "JSON arguments for this operation."},
    {"args-file", FlagRole::Args, "Load --args JSON from a file instead of inline. Use - to read standard input."},
    {"type-hint", FlagRole::Hint, "Godot Variant type of --value."},
    {"confirm", FlagRole::Confirm, "Authorize this step. Always required for --managed, --resource and exec."},
    {"as", FlagRole::Alias, "Bind the result for later steps. Use 1-64 letters, digits, underscores or hyphens."},
    {"backend", FlagRole::Backend, "Select the engine backend, default godot."},
};

struct ComposedParseResult {
  bool ok = false;
  std::string error;
  std::string suggestion;
  InvocationPlan plan;
};

bool read_confirm(std::string text, bool& confirm);

bool is_composed_option(std::string_view name);

ComposedParseResult parse_composed(const std::vector<std::string>& argv);

}  // namespace spec
}  // namespace cli
}  // namespace gda