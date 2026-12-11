#pragma once

#include <string>
#include <vector>

#include "app/commands/context.hpp"
#include "app/native.hpp"
#include "model/json_value.hpp"
#include "spec/invocation_plan.hpp"

namespace gda {
namespace cli {
namespace app {

struct ApiInvocation {
  std::string tool;
  model::JsonValue args;
};

ApiInvocation plan_to_api_invocation(const spec::InvocationPlan& plan);

int execute_composed(const CommandContext& context, const spec::InvocationPlan& plan,
                      const ChannelFactory& factory = ChannelFactory());

}  // namespace app
}  // namespace cli
}  // namespace gda
