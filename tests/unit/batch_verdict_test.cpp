#include "tools/base/batch_verdict.hpp"

#include <gtest/gtest.h>

#include "util/json_value.hpp"

using game_develop_autopilot::batch_detail::op_succeeded;
using game_develop_autopilot::batch_detail::stamp_rollback_skipped;

namespace {
game_develop_autopilot::util::JsonValue make(const char *key, const char *val) {
  game_develop_autopilot::util::JsonValue j(game_develop_autopilot::util::JsonValue::object_tag);
  j[key] = game_develop_autopilot::util::JsonValue(val);
  return j;
}
} // namespace

TEST(BatchVerdictTest, PlainOkSucceeds) {
  EXPECT_TRUE(op_succeeded(make("result", "ok")));
}

TEST(BatchVerdictTest, TopLevelErrorFails) {
  EXPECT_FALSE(op_succeeded(make("error", "boom")));
}

TEST(BatchVerdictTest, StructuredErrorFailsWithoutTopLevelError) {
  game_develop_autopilot::util::JsonValue j(game_develop_autopilot::util::JsonValue::object_tag);
  game_develop_autopilot::util::JsonValue se(game_develop_autopilot::util::JsonValue::object_tag);
  se["code"] = game_develop_autopilot::util::JsonValue("backend_down");
  j["structured_error"] = std::move(se);
  EXPECT_FALSE(op_succeeded(j));
}

TEST(BatchVerdictTest, RuntimeErrorFails) {
  game_develop_autopilot::util::JsonValue j(game_develop_autopilot::util::JsonValue::object_tag);
  j["runtime_error"] = game_develop_autopilot::util::JsonValue(true);
  EXPECT_FALSE(op_succeeded(j));
}

TEST(BatchVerdictTest, SnapshotFailureReportsNoRollbackAndReason) {
  game_develop_autopilot::util::JsonValue j(game_develop_autopilot::util::JsonValue::object_tag);
  stamp_rollback_skipped(j, "undo snapshot failed");

  const game_develop_autopilot::util::JsonValue *rolled = j.Find("rolled_back");
  ASSERT_NE(rolled, nullptr);
  EXPECT_EQ(rolled->GetInt(), 0);
  const game_develop_autopilot::util::JsonValue *reason =
      j.Find("rollback_skipped_reason");
  ASSERT_NE(reason, nullptr);
  EXPECT_EQ(reason->GetString(), "undo snapshot failed");
}
