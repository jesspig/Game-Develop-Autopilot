#include "support/source_tree.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(ScenePathUtf8Test, UsesExplicitUtf8ConversionForNodePaths) {
  const std::string source =
      gda_test::read_source("src/util/scene_path.hpp");
  EXPECT_NE(source.find("godot::String::utf8(clean.c_str()"), std::string::npos);
  EXPECT_EQ(source.find("godot::String(clean.c_str())"), std::string::npos);
}
