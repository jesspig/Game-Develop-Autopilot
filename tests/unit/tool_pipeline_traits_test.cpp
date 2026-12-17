#include "tools/base/tool_pipeline.hpp"
#include "tools/base/tool_lifecycle.hpp"
#include "tools/base/tool_spec.hpp"
#include "util/tool_image_content.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

namespace {

game_develop_autopilot::ToolSpec make_plain_spec() {
  game_develop_autopilot::ToolSpec spec;
  spec.name = "dummy_no_flags";
  spec.description = "passthrough probe";
  spec.category = "Test";
  spec.side_effect = game_develop_autopilot::SideEffect::None;
  spec.flags = game_develop_autopilot::tool_flags::kNone;
  spec.handler = [](const game_develop_autopilot::util::JsonValue &) {
    return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
  };
  return spec;
}

void expect_native_image(const game_develop_autopilot::util::JsonValue &image,
                         const std::string &data) {
  ASSERT_TRUE(image.IsObject());
  ASSERT_NE(image.Find("type"), nullptr);
  EXPECT_EQ(image.Find("type")->GetString(), "image");
  ASSERT_NE(image.Find("data"), nullptr);
  EXPECT_EQ(image.Find("data")->GetString(), data);
  ASSERT_NE(image.Find("mimeType"), nullptr);
  EXPECT_EQ(image.Find("mimeType")->GetString(), "image/png");
}

} // namespace

TEST(ToolLifecycleBuilderTest, DerivesFlagsAndRiskFromSideEffect) {
  const auto read = game_develop_autopilot::ToolSpec::builder()
                        .name("read_probe")
                        .desc("read only")
                        .category("Test")
                        .side_effect(game_develop_autopilot::SideEffect::None)
                        .flags(game_develop_autopilot::tool_flags::kMeta)
                        .build();
  EXPECT_EQ(read.flags, game_develop_autopilot::tool_flags::kMeta);
  EXPECT_EQ(read.risk, game_develop_autopilot::ToolRisk::kNone);

  const auto write = game_develop_autopilot::ToolSpec::builder()
                         .name("write_probe")
                         .desc("scene write")
                         .category("Test")
                         .side_effect(game_develop_autopilot::SideEffect::WritesScene)
                         .flags(game_develop_autopilot::tool_flags::kSceneTarget)
                         .build();
  EXPECT_NE(write.flags & game_develop_autopilot::tool_flags::kMutating, 0u);
  EXPECT_NE(write.flags & game_develop_autopilot::tool_flags::kUndoable, 0u);
  EXPECT_NE(write.flags & game_develop_autopilot::tool_flags::kSceneTarget, 0u);
  EXPECT_EQ(write.risk, game_develop_autopilot::ToolRisk::kLow);

  const auto danger = game_develop_autopilot::ToolSpec::builder()
                          .name("danger_probe")
                          .desc("code execution")
                          .category("Test")
                          .side_effect(game_develop_autopilot::SideEffect::CodeExecute)
                          .flags(game_develop_autopilot::tool_flags::kMeta |
                                 game_develop_autopilot::tool_flags::kLongBlocking)
                          .risk(game_develop_autopilot::ToolRisk::kHigh)
                          .build();
  EXPECT_NE(danger.flags & game_develop_autopilot::tool_flags::kMutating, 0u);
  EXPECT_NE(danger.flags & game_develop_autopilot::tool_flags::kMeta, 0u);
  EXPECT_NE(danger.flags & game_develop_autopilot::tool_flags::kLongBlocking, 0u);
  EXPECT_EQ(danger.risk, game_develop_autopilot::ToolRisk::kHigh);
}

TEST(ToolLifecycleBuilderTest, RejectsDerivedFlagsAndMismatchedRisk) {
  EXPECT_THROW(game_develop_autopilot::ToolSpec::builder()
                   .name("bad")
                   .desc("bad")
                   .category("Test")
                   .side_effect(game_develop_autopilot::SideEffect::None)
                   .flags(game_develop_autopilot::tool_flags::kMutating)
                   .build(),
               std::invalid_argument);
  EXPECT_THROW(game_develop_autopilot::ToolSpec::builder()
                   .name("bad_risk")
                   .desc("bad")
                   .category("Test")
                   .side_effect(game_develop_autopilot::SideEffect::None)
                   .risk(game_develop_autopilot::ToolRisk::kHigh)
                   .build(),
               std::invalid_argument);
}

TEST(ToolLifecycleVersionTest, ConstantsAreCentralized) {
  EXPECT_STREQ(game_develop_autopilot::tool_lifecycle::kDeprecatedSince, "");
  EXPECT_STREQ(game_develop_autopilot::tool_lifecycle::kRemovalVersion, "");
}

TEST(ToolPipelineTraitsTest, AttachImageDataTopLevel) {
  game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::util::JsonValue::Parse(
          R"({"data":"QUJD","format":"png","width":640,"height":480})");
  std::vector<game_develop_autopilot::util::JsonValue> content;
  ASSERT_TRUE(game_develop_autopilot::util::try_attach_image_data(result, content));
  ASSERT_EQ(content.size(), 1u);
  expect_native_image(content[0], "QUJD");
  EXPECT_EQ(result["data"].GetString(), "<attached-as-image-content>");
  ASSERT_TRUE(result["image_attached"].IsBool());
  EXPECT_TRUE(result["image_attached"].GetBool());
}

TEST(ToolPipelineTraitsTest, RejectNonPngFormat) {
  game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::util::JsonValue::Parse(R"({"data":"QUJD","format":"jpg"})");
  std::vector<game_develop_autopilot::util::JsonValue> content;
  std::string reason;
  EXPECT_FALSE(
      game_develop_autopilot::util::try_attach_image_data(result, content, &reason));
  EXPECT_TRUE(content.empty());
  EXPECT_EQ(result["data"].GetString(), "QUJD");
  EXPECT_FALSE(result.Contains("image_attached"));
  EXPECT_EQ(reason, "format is not png");
}

TEST(ToolPipelineTraitsTest, RejectMissingData) {
  game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::util::JsonValue::Parse(
          R"({"result":{"width":100,"height":50}})");
  std::vector<game_develop_autopilot::util::JsonValue> content;
  EXPECT_FALSE(game_develop_autopilot::util::try_attach_image_data(result, content));
  EXPECT_TRUE(content.empty());
  EXPECT_FALSE(result["result"].Contains("image_attached"));
}

TEST(ToolPipelineTraitsTest, RunPostWithoutFlagsPassesThrough) {
  game_develop_autopilot::ToolSpec spec = make_plain_spec();
  game_develop_autopilot::util::JsonValue args =
      game_develop_autopilot::util::JsonValue::Parse(R"({"observe":true})");
  game_develop_autopilot::util::JsonValue result =
      game_develop_autopilot::util::JsonValue::Parse(
          R"({"result":{"ok":true,"width":100}})");
  const std::string before = result.Dump();
  game_develop_autopilot::util::JsonValue out =
      game_develop_autopilot::pipeline::run_post(spec, args, std::move(result));
  EXPECT_EQ(out.Dump(), before);
  EXPECT_FALSE(out["result"].Contains("observe_error"));
  EXPECT_FALSE(out["result"].Contains("scene_path"));
}
