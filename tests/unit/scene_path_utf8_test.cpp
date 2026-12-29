#include "support/source_tree.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(ScenePathUtf8Test, UsesExplicitUtf8ConversionForNodePaths) {
  const std::string source =
      gda_test::read_source("src/util/scene_path.hpp");
  EXPECT_NE(source.find("godot::String::utf8(clean.c_str()"), std::string::npos);
  EXPECT_EQ(source.find("godot::String(clean.c_str())"), std::string::npos);
}

#include "util/scene_verify.hpp"

using game_develop_autopilot::scene_verify::parse_tscn_paths;

TEST(SceneVerifyGuard, EscapedNodeNamesAreUnescaped) {
  int64_t count = 0;
  const auto paths = parse_tscn_paths(
      "[gd_scene format=3]\n[node name=\"a\\\"b\" type=\"Node\"]\n", count);
  ASSERT_EQ(paths.size(), 1u);
  EXPECT_EQ(paths[0], "a\"b");
  EXPECT_EQ(count, 1);
}

TEST(SceneVerifyGuard, MalformedNodeLineDoesNotInflateCount) {
  int64_t count = 0;
  const auto paths = parse_tscn_paths("[node ]\n[node name=\"Root\" type=\"Node\"]\n", count);
  EXPECT_EQ(count, static_cast<int64_t>(paths.size()));
}
TEST(SceneVerifyGuard, AttributeValueDoesNotShadowNameToken) {
  int64_t count = 0;
  const auto paths = parse_tscn_paths(
      "[node type=\"Node name=\\\"fake\\\"\" name=\"a\\\\b\" parent=\".\"]\n", count);
  ASSERT_EQ(paths.size(), 1u);
  EXPECT_EQ(paths[0], "a\\b");
  EXPECT_EQ(count, 1);
}
