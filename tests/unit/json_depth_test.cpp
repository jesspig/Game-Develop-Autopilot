#include <gtest/gtest.h>

#include <string>
#include <type_traits>
#include <utility>

#include "util/json_value.hpp"

using game_develop_autopilot::util::JsonErrorCode;
using game_develop_autopilot::util::JsonError;
using game_develop_autopilot::util::JsonValue;

namespace {

std::string MakeNestedArray(int depth) {
  return std::string(depth, '[') + std::string(depth, ']');
}

void WalkToInnermost(const JsonValue& value, int depth) {
  const JsonValue* current = &value;
  for (int i = 0; i < depth; ++i) {
    ASSERT_TRUE(current->IsArray());
    if (i < depth - 1) {
      ASSERT_EQ(current->Size(), size_t{1});
      current = &current->GetArray()[0];
    } else {
      EXPECT_EQ(current->Size(), size_t{0});
    }
  }
}

} // namespace

TEST(JsonDepthTest, ThousandLevelsParseSuccess) {
  JsonValue value = JsonValue::Parse(MakeNestedArray(1000));
  EXPECT_NO_THROW(JsonValue::Parse(MakeNestedArray(1000)));
  WalkToInnermost(value, 1000);
}

TEST(JsonDepthTest, ThousandAndOneLevelsRejected) {
  try {
    JsonValue::Parse(MakeNestedArray(1001));
    EXPECT_TRUE(false);
  } catch (const JsonError& error) {
    EXPECT_EQ(error.Code(), JsonErrorCode::parse_error);
    EXPECT_NE(std::string(error.what()).find("nesting depth exceeds 1000"), std::string::npos);
  }
}

TEST(JsonDepthTest, DeepCopyPreservesStructure) {
  JsonValue parsed = JsonValue::Parse(MakeNestedArray(1000));
  JsonValue copy(parsed);
  WalkToInnermost(copy, 1000);
}

TEST(JsonDepthTest, DeepCopyAssignmentPreservesStructure) {
  JsonValue parsed = JsonValue::Parse(MakeNestedArray(1000));
  JsonValue copy;
  copy = parsed;
  WalkToInnermost(copy, 1000);
}

TEST(JsonDepthTest, DeepMovePreservesStructure) {
  JsonValue parsed = JsonValue::Parse(MakeNestedArray(1000));
  JsonValue moved(std::move(parsed));
  WalkToInnermost(moved, 1000);
}

TEST(JsonDepthTest, DeepObjectNestingAtLimit) {
  std::string json;
  for (int i = 0; i < 1000; ++i) json += "{\"a\":";
  json += "1";
  json.append(1000, '}');
  JsonValue value = JsonValue::Parse(json);
  const JsonValue* current = &value;
  for (int i = 0; i < 999; ++i) {
    ASSERT_TRUE(current->IsObject());
    current = &current->At("a");
  }
  EXPECT_EQ(current->At("a").GetInt(), int64_t{1});
}

namespace {

game_develop_autopilot::util::ParseLimits SmallLimits() {
  game_develop_autopilot::util::ParseLimits limits;
  limits.max_nodes = 3;
  limits.max_bytes = 64;
  limits.max_depth = 4;
  return limits;
}

} // namespace

TEST(JsonDepthTest, ParseLimitsNodeQuotaRejected) {
  EXPECT_THROW(
      JsonValue::Parse("[1,2,3,4]", game_develop_autopilot::util::DuplicateKeyPolicy::compat,
                       SmallLimits()),
      JsonError);
  EXPECT_NO_THROW(
      JsonValue::Parse("[1,2]", game_develop_autopilot::util::DuplicateKeyPolicy::compat,
                       SmallLimits()));
  EXPECT_THROW(
      JsonValue::Parse("[[],[],[]]", game_develop_autopilot::util::DuplicateKeyPolicy::compat,
                       SmallLimits()),
      JsonError);
}

TEST(JsonDepthTest, ParseLimitsByteQuotaRejected) {
  const std::string json = "\"" + std::string(100, 'q') + "\"";
  EXPECT_THROW(
      JsonValue::Parse(json, game_develop_autopilot::util::DuplicateKeyPolicy::compat,
                       SmallLimits()),
      JsonError);
}

TEST(JsonDepthTest, NestingDepthIterativeMeasurement) {
  EXPECT_EQ(game_develop_autopilot::util::json_nesting_depth(JsonValue(1)), size_t{1});
  EXPECT_EQ(game_develop_autopilot::util::json_nesting_depth(JsonValue::Parse("[[], {}]")), size_t{2});
  EXPECT_EQ(game_develop_autopilot::util::json_nesting_depth(
                JsonValue::Parse(MakeNestedArray(40))),
            size_t{40});
  EXPECT_EQ(game_develop_autopilot::util::json_nesting_depth(
                JsonValue::Parse(MakeNestedArray(1000))),
            size_t{1000});
}

namespace {

template <typename T, typename = void> struct HasCharIndex : std::false_type {};
template <typename T>
struct HasCharIndex<T, std::void_t<decltype(std::declval<T &>()['a'])>>
    : std::true_type {};

} // namespace

static_assert(!HasCharIndex<JsonValue>::value,
              "char index must not silently select the array overload");

TEST(JsonDepthTest, ParseLimitsHardCeilingCannotBeRaised) {
  game_develop_autopilot::util::ParseLimits limits;
  limits.max_depth = 1001;
  EXPECT_THROW(JsonValue::Parse("[1]", game_develop_autopilot::util::DuplicateKeyPolicy::compat, limits), JsonError);
  limits.max_depth = 1000;
  limits.max_nodes = 1000001;
  EXPECT_THROW(JsonValue::Parse("[1]", game_develop_autopilot::util::DuplicateKeyPolicy::compat, limits), JsonError);
  limits.max_nodes = 1000000;
  EXPECT_NO_THROW(JsonValue::Parse(MakeNestedArray(1000), game_develop_autopilot::util::DuplicateKeyPolicy::compat, limits));
}

TEST(JsonDepthTest, ParseLimitsDepthRejected) {
  game_develop_autopilot::util::ParseLimits depth_limits = SmallLimits();
  depth_limits.max_nodes = 100;
  EXPECT_THROW(
      JsonValue::Parse(MakeNestedArray(5),
                       game_develop_autopilot::util::DuplicateKeyPolicy::compat,
                       depth_limits),
      JsonError);
  EXPECT_NO_THROW(
      JsonValue::Parse(MakeNestedArray(4),
                       game_develop_autopilot::util::DuplicateKeyPolicy::compat,
                       depth_limits));
}
