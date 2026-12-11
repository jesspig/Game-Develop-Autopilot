#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace spec {

enum class Verb : int { kGet, kSet, kList, kCall, kSignal, kTree, kResource, kFile, kExec, kTxn, kWatch };

struct RefLocator {
  std::string dimension;
  std::string value;
};

struct MemberSpec {
  std::string kind;
  std::string name;
};

struct InvocationPlan {
  std::string backend;
  Verb verb = Verb::kGet;
  RefLocator ref;
  MemberSpec member;
  model::JsonValue value;
  std::vector<std::string> flags;
};

const char* const kVerbNames[] = {
  "get", "set", "list", "call", "signal", "tree",
  "resource", "file", "exec", "txn", "watch"
};
constexpr std::size_t kVerbCount = 11;

const char* const kRefDimensions[] = {
  "scene", "resource", "object-id", "memory", "class",
  "singleton", "monitor", "group", "logs", "debugger",
  "docs", "process"
};
constexpr std::size_t kRefDimensionCount = 12;

std::string verb_name(Verb verb);
bool parse_verb(const std::string& text, Verb& out);
bool plan_to_json(const InvocationPlan& plan, std::string& out, std::string& error);

}  // namespace spec
}  // namespace cli
}  // namespace gda
