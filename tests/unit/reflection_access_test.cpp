#include "composition/reflection_access.hpp"

#include <gtest/gtest.h>

namespace detail = game_develop_autopilot::composition::reflection_detail;

TEST(ReflectionAccessTest, RejectsCaseVariantsOfRestrictedMembers) {
  EXPECT_FALSE(detail::member_access_error("free", true).empty());
  EXPECT_FALSE(detail::member_access_error("QueueFree", true).empty());
  EXPECT_FALSE(detail::member_access_error("SET_SCRIPT", true).empty());
  EXPECT_FALSE(detail::member_access_error("Call", false).empty());
}

TEST(ReflectionAccessTest, RejectsPascalCaseFileOperationProperties) {
  EXPECT_EQ(detail::member_access_error("SavePath", true), "file operations require a dedicated verb");
  EXPECT_EQ(detail::member_access_error("LoadFile", false), "file operations require a dedicated verb");
  EXPECT_EQ(detail::member_access_error("ExportData", true), "file operations require a dedicated verb");
  EXPECT_EQ(detail::member_access_error("CaptureTarget", true), "file operations require a dedicated verb");
  EXPECT_EQ(detail::member_access_error("RESOURCE_PATH", true), "restricted path mutation");
}

TEST(ReflectionAccessTest, AllowsOrdinaryPropertiesAndReadOfPath) {
  EXPECT_TRUE(detail::member_access_error("position", true).empty());
  EXPECT_TRUE(detail::member_access_error("Visible", true).empty());
  EXPECT_TRUE(detail::member_access_error("ResourcePath", false).empty());
  EXPECT_TRUE(detail::member_access_error("resource_path", false).empty());
}

TEST(ReflectionAccessTest, RejectsInvalidNamesAndRestrictedClassesCaseInsensitively) {
  EXPECT_EQ(detail::invalid_member_name_error(""), "invalid or internal member");
  EXPECT_EQ(detail::invalid_member_name_error("_hidden"), "invalid or internal member");
  EXPECT_EQ(detail::invalid_member_name_error(std::string("a\0b", 3)), "invalid or internal member");
  EXPECT_TRUE(detail::is_restricted_singleton_class("OS"));
  EXPECT_TRUE(detail::is_restricted_singleton_class("os"));
  EXPECT_TRUE(detail::is_restricted_singleton_class("ResourceSaver"));
  EXPECT_FALSE(detail::is_restricted_singleton_class("Node"));
}
