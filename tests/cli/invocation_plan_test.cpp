#include <gtest/gtest.h>

#include <string>

#include "spec/invocation_plan.hpp"

TEST(InvocationPlan, VerbNamesMatchEnumOrder) {
  EXPECT_EQ(gda::cli::spec::verb_name(gda::cli::spec::Verb::kGet), "get");
  EXPECT_EQ(gda::cli::spec::verb_name(gda::cli::spec::Verb::kWatch), "watch");
}

TEST(InvocationPlan, ParseVerbRejectsUnknownNames) {
  gda::cli::spec::Verb verb = gda::cli::spec::Verb::kGet;
  EXPECT_TRUE(gda::cli::spec::parse_verb("set", verb));
  EXPECT_EQ(verb, gda::cli::spec::Verb::kSet);
  EXPECT_FALSE(gda::cli::spec::parse_verb("nope", verb));
}

TEST(InvocationPlan, JsonRoundTripPreservesIdentity) {
  gda::cli::spec::InvocationPlan plan;
  plan.backend = "godot";
  plan.verb = gda::cli::spec::Verb::kCall;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "method";
  plan.member.name = "find_children";
  plan.value = gda::cli::model::JsonValue::array();
  plan.value.push(gda::cli::model::JsonValue::string("Enemy*"));
  plan.call_args = gda::cli::model::JsonValue::array();
  plan.call_args.push(gda::cli::model::JsonValue::number(2.0));
  plan.call_args.push(gda::cli::model::JsonValue::boolean(true));
  plan.type_hint = "Array";
  plan.confirm = true;
  plan.flags.push_back("--timeout=5");

  std::string text;
  std::string error;
  ASSERT_TRUE(gda::cli::spec::plan_to_json(plan, text, error)) << error;

  gda::cli::spec::InvocationPlan parsed;
  ASSERT_TRUE(gda::cli::spec::plan_from_json(text, parsed, error)) << error;
  EXPECT_EQ(parsed.backend, plan.backend);
  EXPECT_EQ(parsed.verb, plan.verb);
  EXPECT_EQ(parsed.ref.dimension, plan.ref.dimension);
  EXPECT_EQ(parsed.ref.value, plan.ref.value);
  EXPECT_EQ(parsed.member.name, plan.member.name);
  EXPECT_EQ(parsed.value.size(), 1u);
  ASSERT_EQ(parsed.call_args.size(), 2u);
  EXPECT_DOUBLE_EQ(parsed.call_args.items()[0].as_number(), 2.0);
  EXPECT_TRUE(parsed.call_args.items()[1].as_boolean());
  EXPECT_TRUE(parsed.confirm);
  ASSERT_EQ(parsed.flags.size(), 1u);
  EXPECT_EQ(parsed.flags[0], "--timeout=5");
}

TEST(InvocationPlan, PreservesObjectArgumentsAndOptionalBinding) {
  using namespace gda::cli::spec;
  InvocationPlan plan;
  plan.backend = "godot";
  plan.verb = Verb::kCreate;
  plan.ref = {"class", "Node2D"};
  plan.call_args = gda::cli::model::JsonValue::object();
  plan.call_args.set("name", gda::cli::model::JsonValue::string("Hero"));
  std::string text, error;
  ASSERT_TRUE(plan_to_json(plan, text, error));
  EXPECT_EQ(text.find(R"("as")"), std::string::npos);
  plan.as = "hero";
  ASSERT_TRUE(plan_to_json(plan, text, error));
  InvocationPlan parsed;
  ASSERT_TRUE(plan_from_json(text, parsed, error)) << error;
  EXPECT_EQ(parsed.as, plan.as);
  EXPECT_EQ(parsed.call_args.dump_compact(), plan.call_args.dump_compact());
}

TEST(InvocationPlan, RejectsInvalidJson) {
  gda::cli::spec::InvocationPlan plan;
  std::string error;
  EXPECT_FALSE(gda::cli::spec::plan_from_json("[]", plan, error));
  EXPECT_FALSE(error.empty());
}

TEST(InvocationPlan, RejectsMalformedOptionalFieldTypes) {
  const char* cases[] = {
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"member":123})",
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"member":{"kind":7}})",
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"member":{"name":true}})",
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"type_hint":5})",
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"confirm":"true"})",
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"flags":"--x"})",
    R"({"backend":"godot","verb":"get","ref":{"dimension":"scene","value":"."},"flags":[1,"--x"]})",
  };
  for (const char* text : cases) {
    gda::cli::spec::InvocationPlan plan;
    std::string error;
    EXPECT_FALSE(gda::cli::spec::plan_from_json(text, plan, error)) << text;
    EXPECT_FALSE(error.empty()) << text;
  }
}
