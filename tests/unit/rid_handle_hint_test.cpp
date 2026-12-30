#include "util/json_godot.hpp"
#include "util/rid_registry.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(RidHandleHintTest, DistinguishesStoreHandleFromEngineRawRid) {
  const std::string hint =
      game_develop_autopilot::util::unresolved_rid_hint("space_rid");
  EXPECT_NE(hint.find("GDA RID store handle"), std::string::npos);
  EXPECT_NE(hint.find("engine raw RID"), std::string::npos);
  EXPECT_NE(hint.find("space_rid"), std::string::npos);
}

TEST(RidHandleHintTest, ResolveRidRejectsFractionalNumber) {
  using game_develop_autopilot::util::JsonValue;
  using game_develop_autopilot::util::rid_handle_is_int;
  JsonValue args(JsonValue::object_tag);
  args["space_rid"] = JsonValue(1.5);
  EXPECT_FALSE(rid_handle_is_int(args, "space_rid"));
  args["space_rid"] = JsonValue("42");
  EXPECT_FALSE(rid_handle_is_int(args, "space_rid"));
  EXPECT_FALSE(rid_handle_is_int(args, "missing_rid"));
  args["space_rid"] = JsonValue(static_cast<int64_t>(42));
  EXPECT_TRUE(rid_handle_is_int(args, "space_rid"));
}

TEST(RidHandleHintTest, RidIntFromJsonAcceptsBareIntAndSerializedObjects) {
  using game_develop_autopilot::util::JsonValue;
  using game_develop_autopilot::util::rid_int_from_json;
  EXPECT_EQ(rid_int_from_json(JsonValue(static_cast<int64_t>(42))), 42);
  JsonValue rid_obj(JsonValue::object_tag);
  rid_obj["rid"] = JsonValue(static_cast<int64_t>(7));
  EXPECT_EQ(rid_int_from_json(rid_obj), 7);
  JsonValue id_obj(JsonValue::object_tag);
  id_obj["id"] = JsonValue(static_cast<int64_t>(9));
  EXPECT_EQ(rid_int_from_json(id_obj), 9);
  EXPECT_EQ(rid_int_from_json(JsonValue(1.5)), 0);
  EXPECT_EQ(rid_int_from_json(JsonValue("7")), 0);
  EXPECT_EQ(rid_int_from_json(JsonValue(nullptr)), 0);
  JsonValue bad_obj(JsonValue::object_tag);
  bad_obj["rid"] = JsonValue(1.5);
  EXPECT_EQ(rid_int_from_json(bad_obj), 0);
}

TEST(RidHandleHintTest, RealHandlerErrorHelperUsesStoreHandleHint) {
  const auto error = game_develop_autopilot::util::rid_required_error("space_rid");
  const auto *text = error.Find("error");
  ASSERT_NE(text, nullptr);
  ASSERT_TRUE(text->IsString());
  EXPECT_NE(text->GetString().find("GDA RID store handle"), std::string::npos);
  EXPECT_NE(text->GetString().find("engine raw RID"), std::string::npos);
}

#include "support/source_tree.hpp"

TEST(TypeHintGuardTest, UnknownElementTypeIdIsNotCastToVariantEnum) {
  const std::string source = gda_test::read_source("src/util/type_hint.hpp");
  EXPECT_NE(source.find("element_type_id >= 0"), std::string::npos);
  EXPECT_NE(source.find("element_type_id < static_cast<int>(godot::Variant::VARIANT_MAX)"),
            std::string::npos);
}