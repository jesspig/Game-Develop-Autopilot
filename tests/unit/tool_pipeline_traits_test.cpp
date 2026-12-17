#include "tools/base/tool_pipeline.hpp"
#include "tools/base/tool_spec.hpp"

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
