#include <gtest/gtest.h>

#include <string>

#include "app/commands/composed_exec.hpp"
#include "spec/composed_tokens.hpp"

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

TEST(ComposedExec, MapsEveryVerbToExpectedTool) {
  for (int i = 0; i < static_cast<int>(gda::cli::spec::kVerbCount); ++i) {
    gda::cli::spec::InvocationPlan plan;
    plan.verb = static_cast<gda::cli::spec::Verb>(i);
    plan.ref.dimension = "scene";
    plan.ref.value = "Level";
    plan.member.name = "find_children";
    const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
    const std::string verb = gda::cli::spec::verb_name(plan.verb);
    if (plan.verb == gda::cli::spec::Verb::kTree) {
      EXPECT_EQ(invocation.tool, "get_scene_tree") << verb;
      continue;
    }
    if (plan.verb == gda::cli::spec::Verb::kList) {
      EXPECT_EQ(invocation.tool, "api_list") << verb;
      continue;
    }
    EXPECT_EQ(invocation.tool, "api_call") << verb;
    const gda::cli::model::JsonValue* method = invocation.args.find("method");
    ASSERT_NE(method, nullptr) << verb;
    EXPECT_FALSE(method->as_string().empty()) << verb;
  }
}

TEST(ComposedExec, UsesSetIndexedForDotPath) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kSet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "transform.origin";
  plan.value = gda::cli::model::JsonValue::array();
  plan.value.push(gda::cli::model::JsonValue::number(1.0));
  plan.confirm = true;

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  const gda::cli::model::JsonValue* method = invocation.args.find("method");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->as_string(), "set_indexed");
  const gda::cli::model::JsonValue* args = invocation.args.find("args");
  ASSERT_NE(args, nullptr);
  ASSERT_EQ(args->size(), 2u);
  EXPECT_EQ(args->items()[0].as_string(), "transform.origin");
}

TEST(ComposedExec, ExpandsCallArgsIntoTopLevelArguments) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kCall;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "method";
  plan.member.name = "find_children";
  plan.call_args = gda::cli::model::JsonValue::array();
  plan.call_args.push(gda::cli::model::JsonValue::string("Enemy*"));
  plan.call_args.push(gda::cli::model::JsonValue::number(2.0));

  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  const gda::cli::model::JsonValue* method = invocation.args.find("method");
  ASSERT_NE(method, nullptr);
  EXPECT_EQ(method->as_string(), "find_children");
  const gda::cli::model::JsonValue* args = invocation.args.find("args");
  ASSERT_NE(args, nullptr);
  ASSERT_TRUE(args->is_array());
  ASSERT_EQ(args->size(), 2u);
  EXPECT_EQ(args->items()[0].as_string(), "Enemy*");
  EXPECT_DOUBLE_EQ(args->items()[1].as_number(), 2.0);
}

TEST(ComposedExec, GlobalFlagsFromArgvDoNotLeakIntoCallArgs) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "position",
                                   "--project", "/tmp/some-project", "--format", "json"};
  const gda::cli::spec::ComposedParseResult parsed = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(parsed.ok) << parsed.error;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(parsed.plan);
  const gda::cli::model::JsonValue* call_args = invocation.args.find("args");
  ASSERT_NE(call_args, nullptr);
  ASSERT_EQ(call_args->size(), 1u);
  EXPECT_EQ(call_args->items()[0].as_string(), "position");
}

TEST(ComposedExec, ListVerbBuildsApiListArgs) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kList;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "what";
  plan.member.name = "methods";
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  EXPECT_EQ(invocation.tool, "api_list");
  const gda::cli::model::JsonValue* what = invocation.args.find("what");
  ASSERT_NE(what, nullptr);
  EXPECT_EQ(what->as_string(), "methods");
  EXPECT_EQ(invocation.args.find("method"), nullptr);
}

TEST(ComposedExec, TypeHintIsEmittedForServer) {
  gda::cli::spec::InvocationPlan plan;
  plan.verb = gda::cli::spec::Verb::kSet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "position";
  plan.value = gda::cli::model::JsonValue::array();
  plan.value.push(gda::cli::model::JsonValue::number(15.0));
  plan.value.push(gda::cli::model::JsonValue::number(25.0));
  plan.type_hint = "Vector2";
  plan.confirm = true;
  const gda::cli::app::ApiInvocation invocation = gda::cli::app::plan_to_api_invocation(plan);
  const gda::cli::model::JsonValue* hint = invocation.args.find("type_hint");
  ASSERT_NE(hint, nullptr);
  EXPECT_EQ(hint->as_string(), "Vector2");
}
