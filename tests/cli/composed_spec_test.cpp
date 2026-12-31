#include <gtest/gtest.h>

#include "app/composed_manifest.hpp"
#include "spec/composed_tokens.hpp"
#include "spec/legacy_contract_table.hpp"

namespace {

using namespace gda::cli;

TEST(ComposedSpec, ManifestHelpAndGrammarAgree) {
  const auto manifest = app::composed_manifest();
  ASSERT_NE(manifest.find("capabilities"), nullptr);
  ASSERT_NE(manifest.find("contract"), nullptr);
  const auto* locals = manifest.find("contract")->find("local_flags");
  ASSERT_NE(locals, nullptr);
  EXPECT_EQ(manifest.dump_compact().find("--process"), std::string::npos);
  for (const auto& rule : gda::cli::spec::legacy_contract::rules) {
    const std::string name(rule.name);
    SCOPED_TRACE(name);
    EXPECT_EQ(spec::verb_name(rule.verb), name);
    const auto* info = manifest.find("capabilities")->find(name);
    ASSERT_NE(info, nullptr);
    ASSERT_NE(locals->find(name), nullptr);
    model::JsonValue help;
    std::string error;
    ASSERT_TRUE(app::composed_help({name, "--help"}, help, error)) << error;
    ASSERT_NE(help.find("flags"), nullptr);
    EXPECT_EQ(help.find("flags")->dump_compact(), locals->find(name)->dump_compact());
    EXPECT_EQ(info->find("ref_dimensions")->dump_compact(), help.find("ref_dimensions")->dump_compact());
    EXPECT_EQ(info->find("confirm")->as_boolean(), spec::is_high_risk_verb(rule.verb));
    for (const auto& flag : locals->find(name)->items()) {
      const auto& key = flag.as_string();
      EXPECT_TRUE(spec::is_composed_option(key.substr(2)));
      ASSERT_TRUE(app::composed_help({name, key, "--help"}, help, error)) << error;
      ASSERT_NE(help.find("description"), nullptr);
      EXPECT_FALSE(help.find("description")->as_string().empty());
    }
  }
}

TEST(ComposedSpec, DescribesBridgeLocators) {
  model::JsonValue help;
  std::string error;
  ASSERT_TRUE(app::composed_help({"get", "--managed", "--help"}, help, error));
  EXPECT_TRUE(help.find("confirm")->as_boolean());
  EXPECT_TRUE(help.find("member_required")->as_boolean());
  ASSERT_TRUE(app::composed_help({"list", "--managed", "--help"}, help, error));
  EXPECT_EQ(help.find("what")->dump_compact(), R"(["properties","methods","signals"])");
  EXPECT_FALSE(app::composed_help({"signal", "--managed", "--help"}, help, error));
  ASSERT_TRUE(app::composed_help({"exec", "--runtime", "--help"}, help, error));
  EXPECT_EQ(help.find("target")->as_string(), "session_id");
  EXPECT_TRUE(help.find("confirm")->as_boolean());
  ASSERT_NE(help.find("result"), nullptr);
  for (auto op : {"session", "log", "breakpoints", "request_id"}) {
    EXPECT_NE(help.find("result")->as_string().find(op), std::string::npos);
  }
  ASSERT_TRUE(app::composed_help({"get", "--runtime", "--help"}, help, error));
  EXPECT_EQ(help.find("target")->as_string(), "request_id");
  EXPECT_FALSE(help.find("confirm")->as_boolean());
  EXPECT_FALSE(app::composed_help({"list", "--runtime", "--help"}, help, error));
}

TEST(ComposedSpec, FiltersManifestByVerbAndDimension) {
  using namespace gda::cli;
  model::JsonValue out;
  std::string error;
  ASSERT_TRUE(app::composed_manifest_filter("get", "scene", out, error)) << error;
  EXPECT_EQ(out.find("filter")->find("verb")->as_string(), "get");
  EXPECT_EQ(out.find("filter")->find("dimension")->as_string(), "scene");
  EXPECT_EQ(out.find("commands")->dump_compact(), "[\"get\"]");
  ASSERT_NE(out.find("capabilities")->find("get"), nullptr);
  EXPECT_EQ(out.find("capabilities")->size(), 1u);
  EXPECT_EQ(out.find("capabilities")->find("get")->find("ref_dimensions")->dump_compact(), "[\"scene\"]");
  EXPECT_FALSE(out.find("capabilities")->find("get")->find("confirm")->as_boolean());
  ASSERT_TRUE(app::composed_manifest_filter("", "runtime", out, error)) << error;
  EXPECT_EQ(out.find("commands")->dump_compact(), "[\"get\",\"exec\"]");
  EXPECT_EQ(out.find("capabilities")->find("get")->find("ref_dimensions")->dump_compact(), "[\"runtime\"]");
  EXPECT_TRUE(out.find("capabilities")->find("exec")->find("confirm")->as_boolean());
  ASSERT_TRUE(app::composed_manifest_filter("tree", "runtime", out, error)) << error;
  EXPECT_EQ(out.find("commands")->dump_compact(), "[]");
  EXPECT_EQ(out.find("capabilities")->size(), 0u);
  EXPECT_FALSE(app::composed_manifest_filter("nope", "", out, error));
  EXPECT_FALSE(app::composed_manifest_filter("", "nope", out, error));
  ASSERT_TRUE(app::composed_manifest_filter("", "", out, error)) << error;
  ASSERT_NE(out.find("contract"), nullptr);
}

TEST(ComposedSpec, NarrowsHelpByFlagAndVerb) {
  model::JsonValue help;
  std::string error;
  ASSERT_TRUE(app::composed_help({}, help, error));
  EXPECT_NE(help.find("commands"), nullptr);
  EXPECT_EQ(help.find("capabilities"), nullptr);
  ASSERT_TRUE(app::composed_help({"--class", "--help"}, help, error));
  ASSERT_NE(help.find("verbs"), nullptr);
  EXPECT_EQ(help.find("verbs")->dump_compact(), R"(["list","create"])");
  ASSERT_TRUE(app::composed_help({"get", "--resource", "--help"}, help, error));
  ASSERT_NE(help.find("confirm"), nullptr);
  EXPECT_TRUE(help.find("confirm")->as_boolean());
  ASSERT_TRUE(app::composed_help({"create", "--pretty", "--args", "--help"}, help, error));
  EXPECT_EQ(help.find("args")->as_string(), "object");
  EXPECT_NE(help.find("args_help")->as_string().find("parent"), std::string::npos);
  ASSERT_TRUE(app::composed_help({"call", "--help"}, help, error));
  EXPECT_EQ(help.find("args")->as_string(), "array");
  EXPECT_FALSE(app::composed_help({"get", "--method", "--help"}, help, error));
  EXPECT_FALSE(app::composed_help({"--unknown", "--help"}, help, error));
  EXPECT_FALSE(app::composed_help({"unknown", "--help"}, help, error));
  EXPECT_FALSE(app::composed_help({"get", "--scene", "--group", "--help"}, help, error));
}


TEST(ComposedSpec, HelpRejectsInvalidConfirmBooleanAndExtraManagementWords) {
  using namespace gda::cli;
  model::JsonValue help;
  std::string error;
  EXPECT_FALSE(app::composed_help({"get", "--confirm=maybe", "--help"}, help, error));
  EXPECT_NE(error.find("invalid boolean for --confirm"), std::string::npos);
  EXPECT_FALSE(app::composed_help({"driver", "list", "bogus", "--help"}, help, error));
  EXPECT_NE(error.find("unknown help topic"), std::string::npos);
}

TEST(ComposedSpec, FilterPrunesUnrelatedLocatorOverrides) {
  using namespace gda::cli;
  model::JsonValue out;
  std::string error;
  ASSERT_TRUE(app::composed_manifest_filter("get", "scene", out, error)) << error;
  const auto* overrides = out.find("capabilities")->find("get")->find("locator_overrides");
  EXPECT_TRUE(overrides == nullptr || overrides->size() == 0u);
  ASSERT_TRUE(app::composed_manifest_filter("get", "runtime", out, error)) << error;
  const auto* runtime_overrides = out.find("capabilities")->find("get")->find("locator_overrides");
  ASSERT_NE(runtime_overrides, nullptr);
  EXPECT_EQ(runtime_overrides->size(), 1u);
  EXPECT_NE(runtime_overrides->find("runtime"), nullptr);
}
}