#include <gtest/gtest.h>

#include <string>

#include "backends/variant_bridge.hpp"

TEST(VariantBridge, RejectsUnknownHint) {
  gda::cli::model::JsonValue value = gda::cli::model::JsonValue::number(1.0);
  std::string out;
  std::string error;
  EXPECT_FALSE(gda::cli::backends::json_to_variant_text(value, "NoSuchType", out, error));
  EXPECT_FALSE(error.empty());
}

TEST(VariantBridge, PassesTextThroughForKnownHint) {
  gda::cli::model::JsonValue value = gda::cli::model::JsonValue::string("hello");
  std::string out;
  std::string error;
  EXPECT_TRUE(gda::cli::backends::json_to_variant_text(value, "String", out, error));
  EXPECT_EQ(out, "hello");
}
