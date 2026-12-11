#include <gtest/gtest.h>

#include <string>

#include "spec/invocation_plan.hpp"

TEST(InvocationPlan, VerbNamesMatchEnumOrder) {
  EXPECT_EQ(gda::cli::spec::verb_name(gda::cli::spec::Verb::kGet), "get");
  EXPECT_EQ(gda::cli::spec::verb_name(gda::cli::spec::Verb::kWatch), "watch");
}

TEST(InvocationPlan, ParseVerbAcceptsFrozenSet) {
  gda::cli::spec::Verb verb = gda::cli::spec::Verb::kGet;
  EXPECT_TRUE(gda::cli::spec::parse_verb("set", verb));
  EXPECT_EQ(verb, gda::cli::spec::Verb::kSet);
  EXPECT_FALSE(gda::cli::spec::parse_verb("nope", verb));
}
