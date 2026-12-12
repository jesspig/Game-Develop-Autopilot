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
}
