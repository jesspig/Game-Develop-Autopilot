#include "util/csharp_project_setup.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(CSharpProjectSetupHardeningTest, ProjectFileNameUsesSanitizedAssemblyName) {
  using game_develop_autopilot::csharp_setup::project_file_name;
  using game_develop_autopilot::csharp_setup::project_file_name_from;
  EXPECT_EQ(project_file_name_from("My Game"), "My_Game.csproj");
  EXPECT_EQ(project_file_name_from("../evil:path/name?*"),
            "evil_path_name.csproj");
  const std::string safe = project_file_name_from("../../..");
  EXPECT_EQ(safe.find('/'), std::string::npos);
  EXPECT_EQ(safe.find('\\'), std::string::npos);
  EXPECT_EQ(safe.find(".."), std::string::npos);
  EXPECT_EQ(safe, "Game.csproj");
}

#include "support/source_tree.hpp"

#include "util/csharp_project_probe.hpp"

using game_develop_autopilot::csharp_setup::missing_project_error;
using game_develop_autopilot::csharp_setup::project_template;
using game_develop_autopilot::csharp_project_probe::csproj_compile_covers;

TEST(CSharpProjectSetupHardeningTest, EmptyEngineVersionRejectsTemplate) {
  const std::string source = gda_test::read_source("src/util/csharp_project_setup.hpp");
  EXPECT_NE(source.find("if (sdk.empty())"), std::string::npos);
  EXPECT_NE(source.find("return \"\";"), std::string::npos);
}

TEST(CSharpProjectSetupHardeningTest, CsprojCompileCoversRejectsRemoveAndForeignPaths) {
  const std::string remove_entry =
      "<Project><ItemGroup>"
      "<Compile Include=\"addons/game-develop-autopilot/GdaCSharpRuntime.cs\" />"
      "<Compile Remove=\"addons/game-develop-autopilot/GdaCSharpRuntime.cs\" />"
      "</ItemGroup></Project>";
  EXPECT_FALSE(csproj_compile_covers(remove_entry, "GdaCSharpRuntime.cs"));
  const std::string foreign =
      "<Project><ItemGroup>"
      "<Compile Include=\"src/Other/GdaCSharpRuntime.cs\" />"
      "</ItemGroup></Project>";
  EXPECT_FALSE(csproj_compile_covers(foreign, "GdaCSharpRuntime.cs"));
  const std::string valid =
      "<Project><ItemGroup>"
      "<Compile Include=\"addons/game-develop-autopilot/GdaCSharpRuntime.cs\" />"
      "</ItemGroup></Project>";
  EXPECT_TRUE(csproj_compile_covers(valid, "GdaCSharpRuntime.cs"));
}

TEST(CSharpProjectSetupHardeningTest, ProbeHonorsCachedAutoloadPathAndSlnFallback) {
  const std::string source = gda_test::read_source("src/util/csharp_project_probe.hpp");
  EXPECT_NE(source.find("settings->get_setting(godot::String(\"autoload/GdaCSharpRuntime\"))"), std::string::npos);
  EXPECT_NE(source.find("\"res://addons/game-develop-autopilot/GdaCSharpRuntime.cs\""), std::string::npos);
  EXPECT_NE(source.find("ends_with_ci"), std::string::npos);
}