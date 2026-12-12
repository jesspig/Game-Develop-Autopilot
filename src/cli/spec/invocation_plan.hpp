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
  model::JsonValue call_args;
  std::string type_hint;
  std::vector<std::string> flags;
  bool confirm = false;
};

extern const char* const kVerbNames[];
extern const std::size_t kVerbCount;
extern const char* const kRefDimensions[];
extern const std::size_t kRefDimensionCount;

std::string verb_name(Verb verb);
bool parse_verb(const std::string& text, Verb& out);
bool is_high_risk_verb(Verb verb);
bool plan_to_json(const InvocationPlan& plan, std::string& out, std::string& error);
bool plan_from_json(const std::string& text, InvocationPlan& out, std::string& error);

}  // namespace spec
}  // namespace cli
}  // namespace gda
