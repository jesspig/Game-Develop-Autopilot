#include <gtest/gtest.h>

#include <string>

#include "spec/invocation_plan.hpp"

namespace {
using gda::cli::spec::InvocationPlan;
using gda::cli::spec::Verb;
}  // namespace

TEST(ComposedSpec, VerbSetIsFrozen) {
  ASSERT_EQ(gda::cli::spec::kVerbCount, 11u);
  const char* const expected[11] = {"get", "set", "list", "call", "signal", "tree",
                                    "resource", "file", "exec", "txn", "watch"};
  for (std::size_t i = 0; i < 11; ++i) EXPECT_EQ(std::string(gda::cli::spec::kVerbNames[i]), expected[i]);
}

TEST(ComposedSpec, RefDimensionsAreFrozen) {
  ASSERT_EQ(gda::cli::spec::kRefDimensionCount, 12u);
  EXPECT_EQ(std::string(gda::cli::spec::kRefDimensions[0]), "scene");
  EXPECT_EQ(std::string(gda::cli::spec::kRefDimensions[11]), "process");
}

TEST(ComposedSpec, PlanIsBackendNeutral) {
  InvocationPlan plan;
  plan.backend = "godot";
  plan.verb = Verb::kGet;
  plan.ref.dimension = "scene";
  plan.ref.value = "Level/Player";
  plan.member.kind = "property";
  plan.member.name = "position";
  EXPECT_EQ(plan.backend, "godot");
  EXPECT_EQ(plan.ref.dimension, "scene");
  EXPECT_EQ(plan.member.name, "position");
  EXPECT_TRUE(plan.value.is_null());
}
