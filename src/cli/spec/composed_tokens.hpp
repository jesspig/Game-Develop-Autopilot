#pragma once

#include <string>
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

ComposedParseResult parse_composed(const std::vector<std::string>& argv);

}  // namespace spec
}  // namespace cli
}  // namespace gda
