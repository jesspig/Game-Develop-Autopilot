#include <gtest/gtest.h>

#include "util/json_value.hpp"

#include <string>

#include "integration/harness.hpp"

namespace {

using gda_integration::IntegrationHarnessWithAllow;

class GameJobsSuite : public IntegrationHarnessWithAllow {
 public:
  GameJobsSuite() : IntegrationHarnessWithAllow("game_runtime") {}
};

game_develop_autopilot::util::JsonValue make_args() {
  return game_develop_autopilot::util::JsonValue(game_develop_autopilot::util::JsonValue::object_tag);
}

game_develop_autopilot::util::JsonValue start_args() {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["confirm"] = game_develop_autopilot::util::JsonValue(true);
  args["action"] = game_develop_autopilot::util::JsonValue("start_job");
  return args;
}

void assert_exact_error(const game_develop_autopilot::util::JsonValue &result,
                        const std::string &expected) {
  const auto *v = result.Find("error");
  ASSERT_NE(v, nullptr) << result.Dump();
  ASSERT_TRUE(v->IsString()) << result.Dump();
  EXPECT_EQ(v->GetString(), expected);
}

TEST_F(GameJobsSuite, StartGameJobMissingOp) {
  game_develop_autopilot::util::JsonValue result = call("game_script", start_args());
  assert_exact_error(
      result, "missing required parameter: op (currently only \"eval\")");
}

TEST_F(GameJobsSuite, StartGameJobUnsupportedOp) {
  game_develop_autopilot::util::JsonValue args = start_args();
  args["op"] = game_develop_autopilot::util::JsonValue("status");
  args["params"] = make_args();
  game_develop_autopilot::util::JsonValue result = call("game_script", args);
  assert_exact_error(
      result,
      "unsupported op: status — start_game_job currently supports op \"eval\" only");
}

TEST_F(GameJobsSuite, StartGameJobMissingParams) {
  game_develop_autopilot::util::JsonValue args = start_args();
  args["op"] = game_develop_autopilot::util::JsonValue("eval");
  game_develop_autopilot::util::JsonValue result = call("game_script", args);
  assert_exact_error(
      result,
      "missing required parameter: params (object passed to the wrapped op "
      "verbatim, e.g. {\"action\":\"script\",\"source_code\":\"...\"})");
}

TEST_F(GameJobsSuite, StartGameJobTimeoutOutOfRange) {
  game_develop_autopilot::util::JsonValue args = start_args();
  args["op"] = game_develop_autopilot::util::JsonValue("eval");
  game_develop_autopilot::util::JsonValue params = make_args();
  params["action"] = game_develop_autopilot::util::JsonValue("script");
  params["source_code"] = game_develop_autopilot::util::JsonValue("func _run() -> void: pass");
  args["params"] = std::move(params);
  args["timeout_ms"] = game_develop_autopilot::util::JsonValue(25001);
  game_develop_autopilot::util::JsonValue result = call("game_script", args);
  assert_exact_error(result,
                     "timeout_ms must be an integer between 1 and 25000");
}

TEST_F(GameJobsSuite, StartGameJobValidArgsNoGameReturnsRuntimeError) {
  game_develop_autopilot::util::JsonValue args = start_args();
  args["op"] = game_develop_autopilot::util::JsonValue("eval");
  game_develop_autopilot::util::JsonValue params = make_args();
  params["action"] = game_develop_autopilot::util::JsonValue("script");
  params["source_code"] = game_develop_autopilot::util::JsonValue("func _run() -> void: pass");
  args["params"] = std::move(params);
  args["wait_ready"] = game_develop_autopilot::util::JsonValue(false);
  game_develop_autopilot::util::JsonValue result = call("game_script", args);
  const auto *error = result.Find("error");
  ASSERT_NE(error, nullptr) << result.Dump();
  ASSERT_TRUE(error->IsString()) << result.Dump();
  EXPECT_FALSE(error->GetString().empty());
}

TEST_F(GameJobsSuite, GetGameJobMissingJobId) {
  auto args = make_args();
  args["action"] = game_develop_autopilot::util::JsonValue("job");
  game_develop_autopilot::util::JsonValue result = call("get_game_state", args);
  assert_exact_error(
      result,
      "missing required parameter: job_id (integer returned by start_game_job)");
}

TEST_F(GameJobsSuite, GetGameJobUnknownJobIdFourPartError) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["job_id"] = game_develop_autopilot::util::JsonValue(999999);
  args["action"] = game_develop_autopilot::util::JsonValue("job");
  game_develop_autopilot::util::JsonValue result = call("get_game_state", args);
  assert_exact_error(
      result,
      "unknown or already collected game job: 999999"
      " — position: get_game_job"
      " — expected: a job_id returned by start_game_job that is still tracked"
      " — action: re-check the start_game_job response for the correct job_id; "
      "jobs are removed once collected or after they expire timeout_ms + 2000 "
      "ms after start");
}

TEST_F(GameJobsSuite, GetGameJobCancelWrongType) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["job_id"] = game_develop_autopilot::util::JsonValue(1);
  args["cancel"] = game_develop_autopilot::util::JsonValue("yes");
  args["action"] = game_develop_autopilot::util::JsonValue("job");
  game_develop_autopilot::util::JsonValue result = call("get_game_state", args);
  assert_exact_error(result, "invalid parameter: cancel must be a boolean");
}

TEST_F(GameJobsSuite, GetGameJobTimeoutNegative) {
  game_develop_autopilot::util::JsonValue args = make_args();
  args["job_id"] = game_develop_autopilot::util::JsonValue(1);
  args["timeout_ms"] = game_develop_autopilot::util::JsonValue(-1);
  args["action"] = game_develop_autopilot::util::JsonValue("job");
  game_develop_autopilot::util::JsonValue result = call("get_game_state", args);
  assert_exact_error(result,
                     "timeout_ms must be an integer between 0 and 25000");
}

} // namespace
