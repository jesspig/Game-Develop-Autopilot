#include <gtest/gtest.h>

#include "backends/backend.hpp"

TEST(CapabilityGuard, ReflectsObjectsAndRestrictsClassOperations) {
  using namespace gda::cli::backends;
  const auto* backend = find_backend("godot");
  ASSERT_NE(backend, nullptr);
  for (auto verb : {"get", "set", "list", "call", "signal"}) {
    for (auto dimension : {"scene", "singleton", "object-id", "resource", "group", "memory"}) {
      EXPECT_TRUE(supports(*backend, verb, dimension)) << verb << " " << dimension;
    }
    EXPECT_EQ(supports(*backend, verb, "class"), std::string(verb) == "list");
    EXPECT_EQ(supports(*backend, verb, "managed"), std::string(verb) != "signal");
    EXPECT_EQ(supports(*backend, verb, "runtime"), std::string(verb) == "get");
    EXPECT_FALSE(supports(*backend, verb, "process"));
  }
  EXPECT_TRUE(supports(*backend, "create", "class"));
  EXPECT_TRUE(supports(*backend, "exec", "runtime"));
  EXPECT_FALSE(supports(*backend, "exec", "managed"));
  EXPECT_FALSE(supports(*backend, "create", "scene"));
  for (auto verb : {"delete", "save", "exec", "tree", "txn", "watch"}) {
    EXPECT_TRUE(supports(*backend, verb, "scene"));
    EXPECT_FALSE(supports(*backend, verb, "singleton"));
  }
  for (auto verb : {"file", "resource"}) {
    EXPECT_TRUE(supports(*backend, verb, "resource"));
    EXPECT_FALSE(supports(*backend, verb, "scene"));
  }
  EXPECT_FALSE(supports(*backend, "unknown", "scene"));
}
