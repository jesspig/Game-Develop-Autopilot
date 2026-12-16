#include <gtest/gtest.h>

#include <string>

#include "backends/backend.hpp"

TEST(CapabilityGuard, GodotSupportsCorePrimitives) {
  const gda::cli::backends::BackendSpec* backend = gda::cli::backends::find_backend("godot");
  ASSERT_NE(backend, nullptr);
  EXPECT_TRUE(gda::cli::backends::supports(*backend, "get", "scene"));
  EXPECT_TRUE(gda::cli::backends::supports(*backend, "call", "singleton"));
  EXPECT_FALSE(gda::cli::backends::supports(*backend, "get", "unknown-dimension"));
}

TEST(CapabilityGuard, DescribeIsJsonObject) {
  const gda::cli::backends::BackendSpec* backend = gda::cli::backends::find_backend("godot");
  ASSERT_NE(backend, nullptr);
  EXPECT_TRUE(gda::cli::backends::describe_json(*backend).is_object());
}

TEST(CapabilityGuard, DeclaredDimensionsHaveResolveBranches) {
  const gda::cli::backends::BackendSpec* backend = gda::cli::backends::find_backend("godot");
  ASSERT_NE(backend, nullptr);
  const char* const resolvable[] = {"scene", "singleton"};
  for (const char* dimension : resolvable) {
    EXPECT_TRUE(gda::cli::backends::supports(*backend, "get", dimension));
    EXPECT_TRUE(gda::cli::backends::supports(*backend, "set", dimension));
    EXPECT_TRUE(gda::cli::backends::supports(*backend, "list", dimension));
    EXPECT_TRUE(gda::cli::backends::supports(*backend, "call", dimension));
  }
}

TEST(CapabilityGuard, RejectsDimensionsWithoutResolveBranches) {
  const gda::cli::backends::BackendSpec* backend = gda::cli::backends::find_backend("godot");
  ASSERT_NE(backend, nullptr);
  const char* const unresolvable[] = {
      "resource", "object-id", "memory", "class", "monitor",
      "group", "logs", "debugger", "docs"};
  for (const char* dimension : unresolvable) {
    EXPECT_FALSE(gda::cli::backends::supports(*backend, "get", dimension));
    EXPECT_FALSE(gda::cli::backends::supports(*backend, "set", dimension));
    EXPECT_FALSE(gda::cli::backends::supports(*backend, "list", dimension));
    EXPECT_FALSE(gda::cli::backends::supports(*backend, "call", dimension));
  }
}

TEST(CapabilityGuard, GodotSupportsProcessToolDispatchForCallOnly) {
  const gda::cli::backends::BackendSpec* backend = gda::cli::backends::find_backend("godot");
  ASSERT_NE(backend, nullptr);
  EXPECT_TRUE(gda::cli::backends::supports(*backend, "call", "process"));
  EXPECT_FALSE(gda::cli::backends::supports(*backend, "get", "process"));
  EXPECT_FALSE(gda::cli::backends::supports(*backend, "set", "process"));
  EXPECT_FALSE(gda::cli::backends::supports(*backend, "list", "process"));
}
