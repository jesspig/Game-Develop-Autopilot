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
