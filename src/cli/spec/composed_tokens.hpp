#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "spec/invocation_plan.hpp"

namespace gda {
namespace cli {
namespace spec {

struct ComposedParseResult {
  bool ok = false;
  std::string error;
  std::string suggestion;
  InvocationPlan plan;
};

bool is_composed_option(std::string_view name);

ComposedParseResult parse_composed(const std::vector<std::string>& argv);

}  // namespace spec
}  // namespace cli
}  // namespace gda
