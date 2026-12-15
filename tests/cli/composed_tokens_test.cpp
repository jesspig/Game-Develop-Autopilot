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

TEST(ComposedTokens, RejectsNonArrayArgs) {
  std::vector<std::string> argv = {"call", "--scene", "Level", "--method", "go",
                                   "--args", "{\"x\":1}", "--confirm"};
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
