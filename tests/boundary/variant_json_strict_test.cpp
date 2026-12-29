#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <stdexcept>
#include <string>

#include "util/variant_json.hpp"

namespace {

using game_develop_autopilot::VariantJson;

godot::Variant strict_parse(const char *json, const char *type_hint) {
  return VariantJson::deserialize_strict(game_develop_autopilot::util::JsonValue::Parse(json), type_hint);
}

} // namespace

TEST(VariantJsonStrictTest, Rect2RejectsConflictingSizeAliases) {
  EXPECT_THROW(
      strict_parse(R"({"size":{"w":10,"h":4,"x":99}})", "Rect2"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, Rect2RejectsMissingSize) {
  EXPECT_THROW(strict_parse(R"({"position":{"x":1,"y":2}})", "Rect2"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Rect2MissingSizeMessage) {
  try {
    strict_parse(R"({"position":{"x":1,"y":2}})", "Rect2");
    FAIL() << "expected std::runtime_error";
  } catch (const std::runtime_error &e) {
    EXPECT_STREQ(e.what(),
                 "invalid Rect2: 'size' must be an object, e.g. "
                 "{\"position\":{\"x\":0,\"y\":0},\"size\":{\"w\":64,\"h\":32}}");
  }
}

TEST(VariantJsonStrictTest, Rect2MissingSizeMessageSurvivesHeapChurn) {
  try {
    strict_parse(R"({"position":{"x":1,"y":2}})", "Rect2");
    FAIL() << "expected std::runtime_error";
  } catch (const std::runtime_error &e) {
    for (int i = 0; i < 32; ++i) {
      std::string scratch(96, static_cast<char>('a' + (i % 26)));
      scratch.assign(scratch.size(), 'z');
    }
    EXPECT_STREQ(e.what(),
                 "invalid Rect2: 'size' must be an object, e.g. "
                 "{\"position\":{\"x\":0,\"y\":0},\"size\":{\"w\":64,\"h\":32}}");
  }
}

TEST(VariantJsonStrictTest, Rect2RejectsNonObject) {
  EXPECT_THROW(strict_parse("[1,2,3]", "Rect2"), std::runtime_error);
}

TEST(VariantJsonStrictTest, Rect2RejectsNonNumericSizeComponent) {
  EXPECT_THROW(strict_parse(R"({"size":{"w":"a","h":4}})", "Rect2"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Rect2iRejectsMissingSizeComponent) {
  EXPECT_THROW(strict_parse(R"({"size":{"w":10}})", "Rect2i"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, AABBRejectsMissingDepth) {
  EXPECT_THROW(strict_parse(R"({"size":{"w":1,"h":2}})", "AABB"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Transform2DRejectsMissingColumns) {
  EXPECT_THROW(strict_parse(R"({"position":{"x":1,"y":2}})", "Transform2D"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Transform2DRejectsTwoColumns) {
  EXPECT_THROW(strict_parse(R"({"columns":[[1,0],[0,1]]})", "Transform2D"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Transform2DRejectsNonNumericColumnElement) {
  EXPECT_THROW(
      strict_parse(R"({"columns":[[1,0],[0,1],["a",6]]})", "Transform2D"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, Transform3DRejectsMissingBasis) {
  EXPECT_THROW(strict_parse(R"({"origin":{"x":1,"y":2,"z":3}})", "Transform3D"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Transform3DRejectsTwoBasisRows) {
  EXPECT_THROW(
      strict_parse(R"({"basis":{"rows":[[1,0,0],[0,1,0]]}})", "Transform3D"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector2RejectsArray) {
  EXPECT_THROW(strict_parse("[1,2]", "Vector2"), std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector2RejectsMissingY) {
  EXPECT_THROW(strict_parse(R"({"x":1})", "Vector2"), std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector2RejectsNonNumericX) {
  EXPECT_THROW(strict_parse(R"({"x":"a","y":2})", "Vector2"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector2iRejectsArray) {
  EXPECT_THROW(strict_parse("[1,2]", "Vector2i"), std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector2ArrayMessage) {
  try {
    strict_parse("[1,2]", "Vector2");
    FAIL() << "expected std::runtime_error";
  } catch (const std::runtime_error &e) {
    EXPECT_STREQ(e.what(),
                 "invalid Vector2: expected a JSON object, e.g. "
                 "{\"x\":0,\"y\":0}");
  }
}

TEST(VariantJsonStrictTest, PlaneRejectsMissingDistance) {
  EXPECT_THROW(strict_parse(R"({"normal":{"x":0,"y":1,"z":0}})", "Plane"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, PlaneRejectsMissingZComponent) {
  EXPECT_THROW(strict_parse(R"({"x":0,"y":1,"d":0})", "Plane"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, PlaneRejectsMixedShapes) {
  EXPECT_THROW(
      strict_parse(R"({"normal":{"x":0,"y":1,"z":0},"x":0,"d":0})", "Plane"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, PlaneRejectsNeitherShape) {
  EXPECT_THROW(strict_parse(R"({"d":0})", "Plane"), std::runtime_error);
}

TEST(VariantJsonStrictTest, PlaneRejectsNonNumericNormalComponent) {
  EXPECT_THROW(
      strict_parse(R"({"normal":{"x":0,"y":"a","z":0},"d":0})", "Plane"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, PlaneRejectsZeroNormalWithDistance) {
  EXPECT_THROW(
      strict_parse(R"({"normal":{"x":0,"y":0,"z":0},"d":-15})", "Plane"),
      std::runtime_error);
  EXPECT_THROW(strict_parse(R"({"x":0,"y":0,"z":0,"d":-15})", "Plane"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, PlaneZeroNormalMessage) {
  try {
    strict_parse(R"({"x":0,"y":0,"z":0,"d":-15})", "Plane");
    FAIL() << "expected std::runtime_error";
  } catch (const std::runtime_error &e) {
    const std::string message = e.what();
    EXPECT_NE(message.find("normal must not be zero"), std::string::npos)
        << message;
    EXPECT_NE(message.find("WorldBoundaryShape3D"), std::string::npos)
        << message;
  }
}

TEST(VariantJsonStrictTest, Vector3RejectsMissingZ) {
  EXPECT_THROW(strict_parse(R"({"x":1,"y":2})", "Vector3"), std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector3iRejectsMissingZ) {
  EXPECT_THROW(strict_parse(R"({"x":1,"y":2})", "Vector3i"), std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector4RejectsMissingW) {
  EXPECT_THROW(strict_parse(R"({"x":1,"y":2,"z":3})", "Vector4"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector4iRejectsMissingW) {
  EXPECT_THROW(strict_parse(R"({"x":1,"y":2,"z":3})", "Vector4i"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, QuaternionRejectsMissingW) {
  EXPECT_THROW(strict_parse(R"({"x":0,"y":0,"z":0})", "Quaternion"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, BasisRejectsMissingRows) {
  EXPECT_THROW(strict_parse(R"({"origin":{"x":0,"y":0,"z":0}})", "Basis"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, BasisRejectsTwoRows) {
  EXPECT_THROW(strict_parse(R"({"rows":[[1,0,0],[0,1,0]]})", "Basis"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, ProjectionRejectsThreeColumns) {
  EXPECT_THROW(
      strict_parse(R"({"columns":[[1,0,0,0],[0,1,0,0],[0,0,1,0]]})",
                   "Projection"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, ProjectionRejectsShortColumn) {
  EXPECT_THROW(
      strict_parse(R"({"columns":[[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0]]})",
                   "Projection"),
      std::runtime_error);
}

TEST(VariantJsonStrictTest, ColorRejectsMissingG) {
  EXPECT_THROW(strict_parse(R"({"r":1,"b":1})", "Color"), std::runtime_error);
}

TEST(VariantJsonStrictTest, ColorRejectsNonNumericAlpha) {
  EXPECT_THROW(strict_parse(R"({"r":1,"g":1,"b":1,"a":"x"})", "Color"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, Vector2iRejectsOutOfRangeDouble) {
  EXPECT_THROW(strict_parse(R"({"x":1e30,"y":0})", "Vector2i"),
               std::runtime_error);
  EXPECT_THROW(strict_parse(R"({"x":0,"y":-1e30})", "Vector2i"),
               std::runtime_error);
}

TEST(VariantJsonStrictTest, IntRejectsOutOfRangeDouble) {
  EXPECT_THROW(strict_parse("1e30", "int"), std::runtime_error);
}

TEST(VariantJsonStrictTest, CallableRejectsNonObject) {
  EXPECT_THROW(strict_parse("[1,2]", "Callable"), std::runtime_error);
}

TEST(VariantJsonStrictTest, CallableRejectsMissingMethod) {
  EXPECT_THROW(strict_parse(R"({"object_id":123})", "Callable"), std::runtime_error);
}

TEST(VariantJsonStrictTest, CallableRejectsMissingObjectId) {
  EXPECT_THROW(strict_parse(R"({"method":"hide"})", "Callable"), std::runtime_error);
}

TEST(VariantJsonStrictTest, SignalRejectsNonObject) {
  EXPECT_THROW(strict_parse("\"resized\"", "Signal"), std::runtime_error);
}

TEST(VariantJsonStrictTest, SignalRejectsMissingSignal) {
  EXPECT_THROW(strict_parse(R"({"object_id":123})", "Signal"), std::runtime_error);
}

TEST(VariantJsonStrictTest, SignalRejectsMissingObjectId) {
  EXPECT_THROW(strict_parse(R"({"signal":"resized"})", "Signal"), std::runtime_error);
}

TEST(VariantJsonTypedTest, Vector2RejectsWrongKind) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("\"oops\""), "vector2"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, Vector2RejectsShortArray) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("[5]"), "vector2"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, Vector2RejectsMissingComponent) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("{\"x\":1}"), "vector2"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, Vector3RejectsShortArray) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("[1,2]"), "vector3"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, QuaternionRejectsShortArray) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("[0,0,0]"), "quaternion"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, IntRejectsWrongKind) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("\"abc\""), "int"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, FloatRejectsWrongKind) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("\"abc\""), "float"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, BoolRejectsWrongKind) {
  EXPECT_THROW(VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("1"), "bool"),
               std::runtime_error);
}

TEST(VariantJsonTypedTest, PackedInt32ArrayRejectsWrongKind) {
  EXPECT_THROW(
      VariantJson::deserialize(game_develop_autopilot::util::JsonValue::Parse("\"abc\""), "packed_int32_array"),
      std::runtime_error);
}

#include "support/source_tree.hpp"

TEST(VariantJsonStrictTest, F6FractionalDoubleRejectedForStrictIntVector) {
  const std::string source = gda_test::read_source("src/util/variant_json.cpp");
  const std::size_t fn = source.find("int64_t strict_int64_value(");
  ASSERT_NE(fn, std::string::npos);
  EXPECT_NE(source.find("std::trunc(value) != value", fn), std::string::npos);
  EXPECT_THROW(strict_parse(R"({"x":1.5,"y":2})", "Vector2i"), std::runtime_error);
  EXPECT_THROW(strict_parse("1.5", "int"), std::runtime_error);
}

TEST(VariantJsonStrictTest, F6MissingResourceReturnsNil) {
  const std::string source = gda_test::read_source("src/util/variant_json.cpp");
  const std::size_t fn = source.find("godot::Variant VariantJson::deserialize(");
  ASSERT_NE(fn, std::string::npos);
  const std::size_t block = source.find("if (j.IsString()) {", fn);
  ASSERT_NE(block, std::string::npos);
  const std::size_t nil = source.find("return godot::Variant();", block);
  ASSERT_NE(nil, std::string::npos);
  EXPECT_LT(nil, source.find("return deserialize_inferred(j);", fn));
}

TEST(VariantJsonStrictTest, F6EmbeddedNulIsRejected) {
  const std::string source = gda_test::read_source("src/util/variant_json.cpp");
  EXPECT_NE(source.find("reject_embedded_nul("), std::string::npos);
  EXPECT_THROW(strict_parse(R"("abc\u0000def")", "String"), std::runtime_error);
  EXPECT_THROW(strict_parse(R"({"a":"b\u0000c"})", ""), std::runtime_error);
  EXPECT_THROW(strict_parse(R"({"a":"b\u0000c"})", "packed_string_array"),
               std::runtime_error);
}
