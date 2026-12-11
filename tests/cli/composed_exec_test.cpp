#include <gtest/gtest.h>

#include <string>

#include "app/commands/composed_exec.hpp"

TEST(ComposedExec, MapsPlanToApiCall) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kSet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "visible";
  plan.value = gda::cli::model::JsonValue::boolean(false);
  plan.confirm = true;

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "api_call");
  const gda::cli::model::JsonValue* locator = invocation.args.find("locator");
  ASSERT_NE(locator, nullptr);
  EXPECT_EQ(locator->as_string(), "scene:Level/Player");
  const gda::cli::model::JsonValue* method = invocation.args.find("method");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->as_string(), "set");
  const gda::cli::model::JsonValue* call_args = invocation.args.find("args");
  ASSERT_NE(call_args, nullptr);
  EXPECT_EQ(call_args->size(), 2u);
}

TEST(ComposedExec, MapsEveryVerbToAMethod) {
  for (int i = 0; i < static_cast<int>(gda::cli::spec::kVerbCount); ++i) {
    gda::cli::spec::InvocationPlan plan;
    plan.verb = static_cast<gda::cli::spec::Verb>(i);
    plan.ref.dimension = "scene";
    plan.ref.value = "Level";
    plan.member.name = "find_children";
    const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
    const gda::cli::model::JsonValue* method = invocation.args.find("method");
    ASSERT_NE(method, nullptr) << gda::cli::spec::verb_name(plan.verb);
    EXPECT_FALSE(method->as_string().empty());
  }
}
