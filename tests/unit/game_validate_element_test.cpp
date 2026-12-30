#include "runtime/game_validate_element.hpp"

#include <gtest/gtest.h>

#include <string>
#include <unordered_map>

namespace validate = game_develop_autopilot::runtime::game_bridge;

TEST(GameValidateElementTest, ResolvesByInstanceIdDespiteSpecialPathCharacters) {
  std::unordered_map<uint64_t, std::string> objects = {
      {42, "Root/CanvasLayer/%Unique:Name.Button"}};
  auto lookup_by_path = [](const std::string &path) -> std::string * {
    if (path.find('%') != std::string::npos ||
        path.find(':') != std::string::npos)
      return nullptr;
    return nullptr;
  };
  validate::ValidateElementBase element;
  element.path = "Root/CanvasLayer/%Unique:Name.Button";
  element.instance_id = 42;
  auto *resolved = validate::resolve_validate_node<std::string>(
      element, lookup_by_path,
      [&](uint64_t id) -> std::string * {
        auto it = objects.find(id);
        return it == objects.end() ? nullptr : &it->second;
      });
  ASSERT_NE(resolved, nullptr);
  EXPECT_EQ(*resolved, element.path);
}
