#include <gtest/gtest.h>

#include <string>

#include "backends/variant_bridge.hpp"

TEST(VariantBridge, TypeWhitelistIsFrozen) {
  ASSERT_EQ(gda::cli::backends::kVariantTypeCount, 38u);
  EXPECT_TRUE(gda::cli::backends::is_variant_type("Vector3"));
  EXPECT_TRUE(gda::cli::backends::is_variant_type("PackedColorArray"));
  EXPECT_FALSE(gda::cli::backends::is_variant_type("NoSuchType"));
}

TEST(VariantBridge, RejectsUnknownHint) {
  gda::cli::model::JsonValue value = gda::cli::model::JsonValue::number(1.0);
  std::string out;
  std::string error;
  EXPECT_FALSE(gda::cli::backends::json_to_variant_text(value, "NoSuchType", out, error));
  EXPECT_FALSE(error.empty());
}

TEST(VariantBridge, ValidatesScalarAndAggregateHints) {
  gda::cli::model::JsonValue text = gda::cli::model::JsonValue::string("hello");
  std::string out;
  std::string error;
  EXPECT_TRUE(gda::cli::backends::json_to_variant_text(text, "String", out, error));
  EXPECT_EQ(out, "hello");

  gda::cli::model::JsonValue vector = gda::cli::model::JsonValue::object();
  vector.set("x", gda::cli::model::JsonValue::number(1.0));
  EXPECT_TRUE(gda::cli::backends::json_to_variant_text(vector, "Vector2", out, error));

  EXPECT_FALSE(gda::cli::backends::json_to_variant_text(text, "Vector2", out, error));
}

TEST(VariantBridge, TextToJsonRoundTrip) {
  gda::cli::model::JsonValue parsed;
  std::string error;
  ASSERT_TRUE(gda::cli::backends::variant_text_to_json("{\"x\":2}", "Vector2", parsed, error)) << error;
  ASSERT_TRUE(parsed.is_object());
  const gda::cli::model::JsonValue* x = parsed.find("x");
  ASSERT_NE(x, nullptr);
  EXPECT_DOUBLE_EQ(x->as_number(), 2.0);
}

TEST(VariantBridge, FailureClearsStaleOutput) {
  using gda::cli::model::JsonValue;
  JsonValue out = JsonValue::object();
  out.set("stale", JsonValue::number(1));
  std::string error;
  EXPECT_FALSE(gda::cli::backends::variant_text_to_json("{not json", "Vector2", out, error));
  EXPECT_TRUE(out.is_null());
  out = JsonValue::object();
  out.set("stale", JsonValue::number(1));
  EXPECT_FALSE(gda::cli::backends::variant_text_to_json("123", "Vector2", out, error));
  EXPECT_TRUE(out.is_null());
}