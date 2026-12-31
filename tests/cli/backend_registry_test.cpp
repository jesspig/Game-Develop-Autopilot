#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

#include "backends/backend.hpp"
#include "spec/parse_global_options_ext.hpp"
#include "spec/invocation_plan.hpp"
#include "spec/legacy_contract_table.hpp"

TEST(BackendRegistry, DefaultBackendIsGodot) {
  EXPECT_EQ(gda::cli::backends::kDefaultBackend, "godot");
  EXPECT_EQ(gda::cli::backends::kBackendEnv, "GDA_BACKEND");
  ASSERT_EQ(gda::cli::backends::kBackendCount, 1u);
  EXPECT_EQ(std::string(gda::cli::backends::kBackendNames[0]), "godot");
}

TEST(BackendRegistry, OnlyGodotRegistered) {
  EXPECT_NE(gda::cli::backends::find_backend("godot"), nullptr);
  EXPECT_EQ(gda::cli::backends::find_backend("blender"), nullptr);
}

TEST(BackendRegistry, DescribeIncludesResolvableDimensionsOnly) {
  const gda::cli::backends::BackendSpec* backend = gda::cli::backends::find_backend("godot");
  ASSERT_NE(backend, nullptr);
  const gda::cli::model::JsonValue doc = gda::cli::backends::describe_json(*backend);
  ASSERT_TRUE(doc.is_object());
  const gda::cli::model::JsonValue* dims = doc.find("ref_dimensions");
  ASSERT_NE(dims, nullptr);
  ASSERT_TRUE(dims->is_array());
  ASSERT_NE(doc.find("capabilities"), nullptr);
  for (const auto& dim : dims->items()) {
    bool supported = false;
    for (const auto& rule : gda::cli::spec::legacy_contract::rules) {
      if (gda::cli::backends::supports(*backend, rule.name, dim.as_string())) supported = true;
    }
    EXPECT_TRUE(supported) << dim.as_string();
  }
  EXPECT_NE(doc.find("capabilities")->find("create"), nullptr);
}

TEST(BackendRegistry, EnvironmentOverride) {
  std::string value;
  auto set_backend_env = [](const char* v) {
#if defined(_WIN32)
    _putenv_s("GDA_BACKEND", v);
#else
    ::setenv("GDA_BACKEND", v, 1);
#endif
  };
  EXPECT_FALSE(gda::cli::spec::backend_from_environment(value));
  set_backend_env("godot");
  EXPECT_TRUE(gda::cli::spec::backend_from_environment(value));
  EXPECT_EQ(value, "godot");
  set_backend_env("");
  EXPECT_FALSE(gda::cli::spec::backend_from_environment(value));
}

TEST(GlobalOptions, EmptyEqualsValueIsRejectedUniformly) {
  using namespace gda::cli::spec;
  OptionsView options;
  ParseFailure failure;
  EXPECT_FALSE(parse_global_options({"gda", "--format="}, options, failure));
  EXPECT_EQ(failure.message, "option --format requires a value");
  EXPECT_FALSE(parse_global_options({"gda", "--pretty="}, options, failure));
  EXPECT_EQ(failure.message, "option --pretty requires a boolean value (true/false)");
  EXPECT_FALSE(parse_global_options({"gda", "--timeout="}, options, failure));
  EXPECT_EQ(failure.message, "option --timeout requires a value");
}

TEST(GlobalOptions, PreservesWhitespaceInSelectorValuesAndTrimsListValues) {
  using namespace gda::cli::spec;
  OptionsView options;
  ParseFailure failure;
  ASSERT_TRUE(parse_global_options({"gda", "--project", "C:/dir with space/ "}, options, failure)) << failure.message;
  std::string text;
  ASSERT_TRUE(options.text("--project", text));
  EXPECT_EQ(text, "C:/dir with space/ ");
  ASSERT_TRUE(parse_global_options({"gda", "--id= id with space "}, options, failure)) << failure.message;
  ASSERT_TRUE(options.text("--id", text));
  EXPECT_EQ(text, " id with space ");
  ASSERT_TRUE(parse_global_options({"gda", "--fields", " name , visible "}, options, failure)) << failure.message;
  ASSERT_TRUE(options.text("--fields", text));
  EXPECT_EQ(text, "name , visible");
}
