#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;

class MetaToolsSuite : public IntegrationHarnessWithAllow {
 public:
  MetaToolsSuite() : IntegrationHarnessWithAllow("code_execute") {}
};

game_develop_autopilot::util::JsonValue make_args() {
  return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
}

std::size_t results_count(const game_develop_autopilot::util::JsonValue &result) {
  const auto *results = result.Find("results");
  if (results == nullptr || !results->IsArray()) {
    return 0;
  }
  return results->GetArray().size();
}

TEST_F(MetaToolsSuite, StatusReportsRunningInstance) {
  const auto result = call("system_status", make_args());
  const auto *status = result.Find("result");
  ASSERT_NE(status, nullptr) << result.Dump();
  const auto *running = status->Find("running");
  ASSERT_NE(running, nullptr);
  ASSERT_TRUE(running->IsBool());
  EXPECT_TRUE(running->GetBool());
}

TEST_F(MetaToolsSuite, SearchToolsKeywordReturnsNonEmptyResults) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["query"] = game_develop_autopilot::util::JsonValue("create_scene_node");
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  const auto *v = result.Find("results");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsArray()) << result.Dump();
  EXPECT_FALSE(v->GetArray().empty());
}

TEST_F(MetaToolsSuite, SearchToolsCategorySceneReturnsNonEmptyResults) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["query"] = game_develop_autopilot::util::JsonValue("create_scene_node");
  args["category"] = game_develop_autopilot::util::JsonValue("Scene");
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  const auto *v = result.Find("results");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsArray()) << result.Dump();
  EXPECT_FALSE(v->GetArray().empty());
}

TEST_F(MetaToolsSuite, SearchToolsTagNodeReturnsNonEmptyResults) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["query"] = game_develop_autopilot::util::JsonValue("create_scene_node");
  game_develop_autopilot::util::JsonValue tags(game_develop_autopilot::util::JsonValue::array_tag);
  tags.PushBack(game_develop_autopilot::util::JsonValue("node"));
  args["tags"] = std::move(tags);
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  const auto *v = result.Find("results");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsArray()) << result.Dump();
  EXPECT_FALSE(v->GetArray().empty());
}

TEST_F(MetaToolsSuite, SearchToolsDefaultsToTwentyResults) {
  game_develop_autopilot::util::JsonValue result = call("search_tools", make_args());
  EXPECT_EQ(results_count(result), static_cast<std::size_t>(20)) << result.Dump();
}

TEST_F(MetaToolsSuite, SearchToolsLimitTenReturnsTenResults) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["limit"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(10));
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  EXPECT_EQ(results_count(result), static_cast<std::size_t>(10)) << result.Dump();
}

TEST_F(MetaToolsSuite, SearchToolsLimitZeroReturnsAllTools) {
  auto categories_args = make_args();
  categories_args["categories"] = game_develop_autopilot::util::JsonValue(true);
  categories_args["limit"] = game_develop_autopilot::util::JsonValue(int64_t{0});
  game_develop_autopilot::util::JsonValue categories = call("search_tools", categories_args);
  const auto *category_list = categories.Find("categories");
  ASSERT_NE(category_list, nullptr) << categories.Dump();
  ASSERT_TRUE(category_list->IsArray()) << categories.Dump();
  std::size_t total = 0;
  for (const auto &category : category_list->GetArray()) {
    const auto *count = category.Find("tool_count");
    ASSERT_NE(count, nullptr) << category.Dump();
    ASSERT_TRUE(count->IsInt()) << category.Dump();
    total += static_cast<std::size_t>(count->GetInt());
  }

  game_develop_autopilot::util::JsonValue args = make_args();
  args["limit"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(0));
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  EXPECT_EQ(results_count(result), total) << result.Dump();
  EXPECT_GT(total, static_cast<std::size_t>(20));
}

TEST_F(MetaToolsSuite, SearchToolsNegativeLimitReturnsInvalidParameter) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["limit"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(-1));
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  const auto *error = result.Find("error");
  ASSERT_NE(error, nullptr) << result.Dump();
  ASSERT_TRUE(error->IsString()) << result.Dump();
  EXPECT_EQ(error->GetString(),
            "invalid parameter: limit must be a non-negative integer");
  EXPECT_EQ(result.Find("results"), nullptr) << result.Dump();
}

TEST_F(MetaToolsSuite, SearchToolsCategoryHonorsLimit) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["category"] = game_develop_autopilot::util::JsonValue("Scene");
  args["limit"] = game_develop_autopilot::util::JsonValue(static_cast<int64_t>(5));
  game_develop_autopilot::util::JsonValue result = call("search_tools", args);
  EXPECT_LE(results_count(result), static_cast<std::size_t>(5)) << result.Dump();
  EXPECT_GT(results_count(result), static_cast<std::size_t>(0)) << result.Dump();
}

TEST_F(MetaToolsSuite, ListCategoriesReturnsNonEmptyCategories) {
  auto categories_args = make_args();
  categories_args["categories"] = game_develop_autopilot::util::JsonValue(true);
  categories_args["limit"] = game_develop_autopilot::util::JsonValue(int64_t{0});
  game_develop_autopilot::util::JsonValue result = call("search_tools", categories_args);
  const auto *v = result.Find("categories");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsArray()) << result.Dump();
  EXPECT_FALSE(v->GetArray().empty());
}

TEST_F(MetaToolsSuite, GetToolDetailExistingReturnsToolShape) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["name"] = game_develop_autopilot::util::JsonValue("create_scene_node");
  game_develop_autopilot::util::JsonValue result = call("get_tool_detail", args);
  const auto *tool = result.Find("tool");
  ASSERT_NE(tool, nullptr) << result.Dump();
  const auto *name = tool->Find("name");
  ASSERT_NE(name, nullptr) << result.Dump();
  ASSERT_TRUE(name->IsString());
  EXPECT_EQ(name->GetString(), "create_scene_node");
  const auto *description = tool->Find("description");
  ASSERT_NE(description, nullptr);
  ASSERT_TRUE(description->IsString());
  EXPECT_FALSE(description->GetString().empty());
  const auto *category = tool->Find("category");
  ASSERT_NE(category, nullptr);
  ASSERT_TRUE(category->IsString());
  EXPECT_FALSE(category->GetString().empty());
  const auto *tags = tool->Find("tags");
  ASSERT_NE(tags, nullptr);
  ASSERT_TRUE(tags->IsArray());
  EXPECT_FALSE(tags->GetArray().empty());
  const auto *schema = tool->Find("input_schema");
  ASSERT_NE(schema, nullptr);
  ASSERT_TRUE(schema->IsObject());
  const auto *schema_type = schema->Find("type");
  ASSERT_NE(schema_type, nullptr) << result.Dump();
  ASSERT_TRUE(schema_type->IsString());
  EXPECT_EQ(schema_type->GetString(), "object");
}

TEST_F(MetaToolsSuite, GetToolDetailMissingToolReportsNotFound) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["name"] = game_develop_autopilot::util::JsonValue("no_such_tool_xyz");
  game_develop_autopilot::util::JsonValue result = call("get_tool_detail", args);
  const auto *v = result.Find("error");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsString());
  EXPECT_EQ(v->GetString(), "tool not found: no_such_tool_xyz");
}

TEST_F(MetaToolsSuite, GetToolDetailMissingNameReportsMissingParameter) {
  game_develop_autopilot::util::JsonValue result = call("get_tool_detail", make_args());
  const auto *v = result.Find("error");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsString());
  EXPECT_EQ(v->GetString(), "missing required parameter: name");
}




TEST_F(MetaToolsSuite, RetiredMetaToolNamesAreUnknown) {
  for (const char *name : {"call_tool", "batch_execute", "ping", "list_categories", "read_file", "capture_game_viewport"}) {
    game_develop_autopilot::util::JsonValue result = call(name, make_args());
    const auto *error = result.Find("error");
    ASSERT_NE(error, nullptr) << result.Dump();
    ASSERT_TRUE(error->IsString()) << result.Dump();
    EXPECT_NE(error->GetString().find("not found"), std::string::npos) << name;
  }
}


} // namespace
