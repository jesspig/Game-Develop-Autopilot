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
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kResource));
  EXPECT_TRUE(gda::cli::spec::is_high_risk_verb(gda::cli::spec::Verb::kFile));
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

TEST(ComposedTokens, RejectsConflictingUnknownOrIncompleteOptions) {
  const std::vector<std::vector<std::string>> invalid = {
      {"get", "--scene", ".", "--project"},
      {"get", "--scene", ".", "--project", "P", "--id", "X"},
      {"get", "--scene", ".", "--project", "--format", "json"},
      {"get", "--scene", ".", "--", "--unknown"},
      {"get", "--scene", ".", "unexpected"},
      {"get", "--scene", ".", "-x"},
      {"get", "--scene", ".", "--property", "name", "--method", "go"},
      {"get", "--scene", ".", "--scene", "Child"},
      {"get", "--scene", ".", "--confirm=false", "--confirm"},
      {"get", "--scene", ".", "--value", "null"},
      {"get", "--scene", ".", "--as", "a.b"},
      {"get", "--object-id", "18446744073709551616"},
      {"create", "--class", "Node", "--scene", "."},
      {"create", "--class", "Node", "--args", "[]"},
      {"set", "--scene", ".", "--property", "name"},
      {"set", "--scene", ".", "--value", "1"},
      {"list", "--class", "Node", "--what", "unknown"},
      {"list", "--class", "Node", "--what", "methods", "--method", "go"},
      {"call", "--process", "name", "--args", "{}"},
      {"call", "--scene", ".", "--method", "go", "--args", "{}"},
      {"signal", "--scene", ".", "--method", "go"},
      {"exec", "--scene", "."},
      {"exec", "--scene", ".", "--args", "null"},
  };
  for (const auto& args : invalid) {
    SCOPED_TRACE(::testing::PrintToString(args));
    const auto result = gda::cli::spec::parse_composed(args);
    EXPECT_FALSE(result.ok);
    EXPECT_FALSE(result.error.empty());
  }
}

TEST(ComposedTokens, ManagedReflectionRequiresConfirmationAndChecksMembers) {
  using namespace gda::cli::spec;
  const std::vector<std::vector<std::string>> valid = {
      {"get", "--managed", "Player", "--property", "Health"},
      {"set", "--managed", "Player", "--property", "Health", "--value", "42"},
      {"list", "--managed", "Player"},
      {"list", "--managed", "Player", "--what", "methods"},
      {"list", "--managed", "Player", "--signal", "Changed"},
      {"call", "--managed", "Player", "--method", "Heal", "--args", "[5]"},
  };
  for (const auto& args : valid) {
    auto result = parse_composed(args);
    ASSERT_TRUE(result.ok) << result.error;
    EXPECT_TRUE(requires_confirmation(result.plan));
    EXPECT_FALSE(result.plan.confirm);
  }
  EXPECT_FALSE(parse_composed({"get", "--managed", "Player"}).ok);
  EXPECT_FALSE(parse_composed({"list", "--managed", "Player", "--what", "enums"}).ok);
  EXPECT_FALSE(parse_composed({"signal", "--managed", "Player", "--signal", "Changed"}).ok);
  EXPECT_FALSE(parse_composed({"call", "--managed", "Player", "--method", "Heal", "--args",
                               "[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17]"}).ok);
}

TEST(ComposedTokens, DistinguishesRuntimeSessionsAndRequestIds) {
  using namespace gda::cli::spec;
  auto submit = parse_composed({"exec", "--runtime", "0", "--args", R"({"code":"return 1"})", "--confirm"});
  ASSERT_TRUE(submit.ok) << submit.error;
  EXPECT_TRUE(requires_confirmation(submit.plan));
  EXPECT_TRUE(submit.plan.confirm);
  auto query = parse_composed({"get", "--runtime", "9223372036854775807"});
  ASSERT_TRUE(query.ok) << query.error;
  EXPECT_FALSE(requires_confirmation(query.plan));
  EXPECT_FALSE(parse_composed({"get", "--runtime", "0"}).ok);
  EXPECT_FALSE(parse_composed({"get", "--runtime", "9223372036854775808"}).ok);
  EXPECT_FALSE(parse_composed({"get", "--runtime", "1", "--property", "name"}).ok);
  EXPECT_FALSE(parse_composed({"get", "--runtime", "1", "--scene", "."}).ok);
  EXPECT_FALSE(parse_composed({"exec", "--runtime", "2147483648", "--args", "{}"}).ok);
  EXPECT_FALSE(parse_composed({"exec", "--runtime=-1", "--args", "{}"}).ok);
  EXPECT_FALSE(parse_composed({"exec", "--runtime", "0"}).ok);
}

TEST(ComposedTokens, BindsObjectsAndReferencesAcrossSteps) {
  using namespace gda::cli::spec;
  auto result = parse_composed({"create", "--class", "Node2D", "--args", R"({"parent":".","name":"Hero"})",
                                "--as", "hero", "--confirm"});
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.plan.as, "hero");
  EXPECT_TRUE(result.plan.call_args.is_object());
  EXPECT_TRUE(parse_composed({"get", "--memory", "hero"}).ok);
  EXPECT_TRUE(parse_composed({"call", "--memory", "hero", "--method", "go", "--args", R"({"$ref":"arguments"})"}).ok);
  EXPECT_TRUE(parse_composed({"get", "--object-id", "18446744073709551615"}).ok);
  EXPECT_TRUE(parse_composed({"set", "--scene", ".", "--property", "z_index", "--value", "-1"}).ok);
  EXPECT_TRUE(parse_composed({"set", "--scene", ".", "--property", "texture", "--value", "null"}).ok);
  EXPECT_TRUE(parse_composed({"set", "--scene", ".", "--property", "position", "--value", R"({"$ref":"pos"})",
                              "--type-hint", "Vector2"}).ok);
  EXPECT_TRUE(parse_composed({"exec", "--scene", ".", "--args", R"({"code":"return root.name"})"}).ok);
  EXPECT_TRUE(parse_composed({"list", "--class", "Node2D", "--method", "rotate"}).ok);
  for (const auto* verb : {"get", "list"}) {
    const auto resource = parse_composed({verb, "--resource", "res://hero.tres"});
    ASSERT_TRUE(resource.ok);
    EXPECT_TRUE(requires_confirmation(resource.plan));
    EXPECT_FALSE(requires_confirmation(parse_composed({verb, "--scene", "."}).plan));
  }
}
