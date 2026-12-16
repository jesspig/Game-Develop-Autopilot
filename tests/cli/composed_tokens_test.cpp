#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "spec/composed_tokens.hpp"

TEST(ComposedTokens, ParsesBackendVerbRefAndValue) {
  std::vector<std::string> argv = {"--backend", "godot", "set", "--scene", "Level/Player",
                                   "--property", "visible", "--value", "false", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.backend, "godot");
  EXPECT_EQ(result.plan.verb, gda::cli::spec::Verb::kSet);
  EXPECT_EQ(result.plan.ref.dimension, "scene");
  EXPECT_EQ(result.plan.ref.value, "Level/Player");
  EXPECT_EQ(result.plan.member.kind, "property");
  EXPECT_EQ(result.plan.member.name, "visible");
  EXPECT_TRUE(result.plan.value.is_boolean());
  EXPECT_TRUE(result.plan.confirm);
}

TEST(ComposedTokens, RejectsUnknownBackendAndVerb) {
  std::vector<std::string> bad_backend = {"--backend", "blender", "get", "--scene", "Level"};
  const gda::cli::spec::ComposedParseResult b = gda::cli::spec::parse_composed(bad_backend);
  EXPECT_FALSE(b.ok);
  EXPECT_NE(b.error.find("unknown backend"), std::string::npos);

  std::vector<std::string> bad_verb = {"nope", "--scene", "Level"};
  const gda::cli::spec::ComposedParseResult v = gda::cli::spec::parse_composed(bad_verb);
  EXPECT_FALSE(v.ok);
  EXPECT_NE(v.error.find("unknown verb"), std::string::npos);
}

TEST(ComposedTokens, RejectsUnsupportedDimension) {
  std::vector<std::string> argv = {"get", "--unknown-dimension", "x"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
}

TEST(ComposedTokens, RejectsMissingVerbOrRef) {
  std::vector<std::string> no_verb = {"--scene", "Level"};
  EXPECT_FALSE(gda::cli::spec::parse_composed(no_verb).ok);
  std::vector<std::string> no_ref = {"get"};
  EXPECT_FALSE(gda::cli::spec::parse_composed(no_ref).ok);
}

TEST(ComposedTokens, ExposesComposedOptionsToGlobalParser) {
  EXPECT_TRUE(gda::cli::spec::is_composed_option("scene"));
  EXPECT_TRUE(gda::cli::spec::is_composed_option("property"));
  EXPECT_TRUE(gda::cli::spec::is_composed_option("value"));
  EXPECT_TRUE(gda::cli::spec::is_composed_option("confirm"));
  EXPECT_TRUE(gda::cli::spec::is_composed_option("backend"));
  EXPECT_TRUE(gda::cli::spec::is_composed_option("type-hint"));
  EXPECT_FALSE(gda::cli::spec::is_composed_option("pretty"));
}

TEST(ComposedTokens, LeavesBackendEmptyForConfigSelection) {
  std::vector<std::string> argv = {"get", "--scene", "Level/Player", "--property", "position"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_TRUE(result.plan.backend.empty());
}

TEST(ComposedTokens, ClassifiesHighRiskVerbs) {
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kSet));
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kCall));
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kSignal));
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kExec));
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kTxn));
  EXPECT_FALSE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kGet));
  EXPECT_FALSE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kList));
  EXPECT_FALSE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kTree));
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kWatch));
  EXPECT_FALSE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kResource));
  EXPECT_FALSE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kFile));
}

TEST(ComposedTokens, ParsesArgsIntoCallArgsNotValue) {
  std::vector<std::string> argv = {"call", "--scene", "Level/Player", "--method", "find_children",
                                   "--args", "[1,2,3]", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_TRUE(result.plan.value.is_null());
  ASSERT_TRUE(result.plan.call_args.is_array());
  ASSERT_EQ(result.plan.call_args.size(), 3u);
  EXPECT_DOUBLE_EQ(result.plan.call_args.items()[0].as_number(), 1.0);
  EXPECT_DOUBLE_EQ(result.plan.call_args.items()[2].as_number(), 3.0);
}


TEST(ComposedTokens, SkipsEqualsFormGlobalOptionWithoutConsumingNextToken) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "p",
                                   "--project=/tmp/some-project", "--format", "json"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.ref.value, "Level");
  EXPECT_TRUE(result.plan.flags.empty());
}

TEST(ComposedTokens, TrailingStringGlobalFlagDoesNotSwallowVerb) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "p", "--project"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.member.name, "p");
}

TEST(ComposedTokens, StringGlobalFlagFollowedByFlagDoesNotConsumeIt) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--project", "--format", "json",
                                   "--property", "p"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.member.name, "p");
  EXPECT_TRUE(result.plan.flags.empty());
}

TEST(ComposedTokens, DashDashSeparatesPositionalsIntoFlags) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "p", "--", "--notaflag"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  ASSERT_EQ(result.plan.flags.size(), 1u);
  EXPECT_EQ(result.plan.flags[0], "--notaflag");
}

TEST(ComposedTokens, MissingRefValueAtEndIsRejected) {
  std::vector<std::string> argv = {"get", "--scene"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("--scene"), std::string::npos);
}

TEST(ComposedTokens, MissingMemberValueBeforeFlagIsRejected) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("--property"), std::string::npos);
}

TEST(ComposedTokens, EqualsFormComposedOptionParsesValue) {
  std::vector<std::string> argv = {"get", "--scene=Level", "--property=p"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.ref.value, "Level");
  EXPECT_EQ(result.plan.member.name, "p");
}
TEST(ComposedTokens, AcceptsObjectArgs) {
  std::vector<std::string> argv = {"call", "--scene", "Level", "--method", "go",
                                   "--args", "{\"x\":1}", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  ASSERT_TRUE(result.plan.call_args.is_object());
  const gda::cli::model::JsonValue* x = result.plan.call_args.find("x");
  ASSERT_NE(x, nullptr);
  EXPECT_DOUBLE_EQ(x->as_number(), 1.0);
}

TEST(ComposedTokens, RejectsInvalidJsonArgs) {
  std::vector<std::string> argv = {"call", "--scene", "Level", "--method", "go",
                                   "--args", "not-json", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("--args"), std::string::npos);
}

TEST(ComposedTokens, ParsesValidTypeHintWithoutFlagPassthrough) {
  std::vector<std::string> argv = {"set", "--scene", "Level", "--property", "visible",
                                   "--value", "true", "--type-hint", "bool", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.type_hint, "bool");
  EXPECT_TRUE(result.plan.flags.empty());
}

TEST(ComposedTokens, RejectsIllegalTypeHint) {
  std::vector<std::string> argv = {"set", "--scene", "Level", "--property", "visible",
                                   "--value", "true", "--type-hint", "NoSuchType", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("NoSuchType"), std::string::npos);
  EXPECT_TRUE(result.plan.flags.empty());
}

TEST(ComposedTokens, RejectsValueMismatchingTypeHint) {
  std::vector<std::string> argv = {"set", "--scene", "Level", "--property", "visible",
                                   "--value", "true", "--type-hint", "Vector2", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("Vector2"), std::string::npos);
}

TEST(ComposedTokens, ConfirmFalseValueDoesNotConfirm) {
  std::vector<std::string> argv = {"set", "--scene", "Level/Player",
                                   "--property", "visible", "--value", "true",
                                   "--confirm=false"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_FALSE(result.plan.confirm);
}

TEST(ComposedTokens, ConfirmRejectsInvalidBooleanValue) {
  std::vector<std::string> argv = {"set", "--scene", "Level/Player",
                                   "--property", "visible", "--value", "true",
                                   "--confirm=banana"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("invalid boolean"), std::string::npos);
}

TEST(ComposedTokens, BareConfirmDoesNotConsumeNextToken) {
  std::vector<std::string> argv = {"--confirm", "get", "--scene", "Level/Player",
                                   "--property", "position"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_TRUE(result.plan.confirm);
  EXPECT_EQ(result.plan.verb, gda::cli::spec::Verb::kGet);
}

TEST(ComposedTokens, SkipsGlobalOptionsAfterVerb) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--property", "position",
                                   "--project", "/tmp/some-project", "--format", "json", "--json"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.verb, gda::cli::spec::Verb::kGet);
  EXPECT_TRUE(result.plan.flags.empty());
}

TEST(ComposedTokens, BooleanGlobalOptionDoesNotConsumeVerb) {
  std::vector<std::string> argv = {"--json", "get", "--scene", "Level", "--property", "position"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.verb, gda::cli::spec::Verb::kGet);
  EXPECT_TRUE(result.plan.flags.empty());
}

TEST(ComposedTokens, ParsesResourceRefDimension) {
  std::vector<std::string> argv = {"resource", "--resource", "res://hero.tres", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.ref.dimension, "resource");
  EXPECT_EQ(result.plan.ref.value, "res://hero.tres");
}

TEST(ComposedTokens, RejectsUnknownDashOption) {
  std::vector<std::string> argv = {"get", "--scene", "Level", "--bogus-option", "x"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("unknown option"), std::string::npos);
}

TEST(ComposedTokens, ParsesProcessToolCallWithObjectArgs) {
  std::vector<std::string> argv = {"call", "--process", "game_input", "--args",
                                   "{\"action\":\"queue\",\"type\":\"key\",\"keycode\":\"A\"}",
                                   "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.verb, gda::cli::spec::Verb::kCall);
  EXPECT_EQ(result.plan.ref.dimension, "process");
  EXPECT_EQ(result.plan.ref.value, "game_input");
  ASSERT_TRUE(result.plan.call_args.is_object());
  const gda::cli::model::JsonValue* action = result.plan.call_args.find("action");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->as_string(), "queue");
  EXPECT_TRUE(result.plan.confirm);
}

TEST(ComposedTokens, RejectsProcessToolCallWithNonObjectArgs) {
  std::vector<std::string> argv = {"call", "--process", "get_game_state", "--args",
                                   "[\"status\"]", "--confirm"};
  const gda::cli::spec::ComposedParseResult result = gda::cli::spec::parse_composed(argv);
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("--args"), std::string::npos);
  EXPECT_NE(result.error.find("object"), std::string::npos);
}
