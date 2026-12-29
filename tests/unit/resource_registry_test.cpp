#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/resource_registry.hpp"
#include "support/source_tree.hpp"

namespace {

using game_develop_autopilot::resource_registry::is_object_id_key;
using game_develop_autopilot::resource_registry::name_key_points_to;
using game_develop_autopilot::resource_registry::oid_key;
using game_develop_autopilot::resource_registry::stale_name_keys;

} // namespace

TEST(ResourceRegistryTest, ObjectIdKeyAcceptsNegativeIntegers) {
  constexpr int64_t negative = -9223370460652037000LL;
  EXPECT_TRUE(is_object_id_key(oid_key(negative)));
  EXPECT_EQ(oid_key(negative), std::to_string(negative));
  EXPECT_TRUE(is_object_id_key("-1"));
  EXPECT_TRUE(is_object_id_key("0"));
  EXPECT_TRUE(is_object_id_key("9223370460652037000"));
}

TEST(ResourceRegistryTest, ObjectIdKeyRejectsNamesAndMalformedNumbers) {
  EXPECT_FALSE(is_object_id_key("name:Player"));
  EXPECT_FALSE(is_object_id_key("-"));
  EXPECT_FALSE(is_object_id_key("--1"));
  EXPECT_FALSE(is_object_id_key("12a"));
  EXPECT_FALSE(is_object_id_key("+1"));
  EXPECT_FALSE(is_object_id_key(""));
}

TEST(ResourceRegistryTest, NameKeyMatchesOnlyMatchingInstance) {
  EXPECT_TRUE(name_key_points_to("name:Enemy", 42, 42));
  EXPECT_FALSE(name_key_points_to("name:Enemy", 42, 43));
  EXPECT_FALSE(name_key_points_to("42", 42, 42));
  EXPECT_FALSE(name_key_points_to("name:", 42, 42));
  EXPECT_FALSE(name_key_points_to("nam:Enemy", 42, 42));
}

TEST(ResourceRegistryTest, StaleNameKeysSelectsMatchingNamedEntries) {
  const std::vector<std::pair<std::string, int64_t>> entries = {
      {"name:Enemy", 42},
      {"name:Player", 7},
      {"42", 42},
      {"7", 7},
      {"name:Ghost", 42},
  };
  const std::vector<std::string> stale = stale_name_keys(entries, 42);
  ASSERT_EQ(stale.size(), 2u);
  EXPECT_EQ(stale[0], "name:Enemy");
  EXPECT_EQ(stale[1], "name:Ghost");
}

TEST(ResourceRegistryTest, StaleNameKeysEmptyWhenNoMatch) {
  const std::vector<std::pair<std::string, int64_t>> entries = {
      {"name:Player", 7}, {"7", 7},
  };
  EXPECT_TRUE(stale_name_keys(entries, 42).empty());
}

TEST(ResourceRegistryTest, NameAndObjectIdKeySpacesAreSeparate) {
  using game_develop_autopilot::resource_registry::lookup_key_by_name;
  EXPECT_EQ(lookup_key_by_name("123"), "name:123");
  EXPECT_EQ(oid_key(123), "123");
  EXPECT_NE(lookup_key_by_name("123"), oid_key(123));
  const std::string header =
      gda_test::read_source("src/core/resource_registry.hpp");
  const std::string impl =
      gda_test::read_source("src/core/resource_registry.cpp");
  EXPECT_NE(header.find("lookup_by_name"), std::string::npos);
  EXPECT_NE(header.find("lookup_by_object_id"), std::string::npos);
  const std::size_t name_fn = impl.find("lookup_by_name(");
  ASSERT_NE(name_fn, std::string::npos);
  const std::size_t next_fn = impl.find("lookup_by_object_id(", name_fn);
  ASSERT_NE(next_fn, std::string::npos);
  const std::string lookup_body = impl.substr(name_fn, next_fn - name_fn);
  EXPECT_EQ(lookup_body.find("is_object_id_key"), std::string::npos);
  EXPECT_NE(impl.find("oid_key(object_id)"), std::string::npos);
}
