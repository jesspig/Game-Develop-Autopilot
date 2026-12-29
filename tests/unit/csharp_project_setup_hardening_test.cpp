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
