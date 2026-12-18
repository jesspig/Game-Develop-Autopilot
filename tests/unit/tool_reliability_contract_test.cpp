#include "core/config.hpp"
#include "util/json_value.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <iostream>
#include <string>

namespace {

using game_develop_autopilot::util::JsonError;
using game_develop_autopilot::util::JsonErrorCode;
using game_develop_autopilot::util::JsonValue;

} // namespace

TEST(ToolReliabilityContractTest, Q5bReferenceIntChannelRejected) {
  JsonValue value(1);
  EXPECT_TRUE(value.IsNumber());
  EXPECT_TRUE(value.IsInt());
  EXPECT_FALSE(value.IsDouble());
  try {
    (void)value.GetDouble();
    FAIL() << "reference GetDouble unexpectedly accepted an integer";
  } catch (const JsonError &error) {
    std::cout << "PROBE Q5b reference error_code="
              << static_cast<int>(error.Code()) << " message=" << error.what()
              << std::endl;
    EXPECT_EQ(error.Code(), JsonErrorCode::deserialization_failed);
  }
}

TEST(ToolReliabilityContractTest, Q4ReferenceDispatchBudget) {
  std::cout << "PROBE Q4 reference default_ms="
            << game_develop_autopilot::GDA_DISPATCH_WAIT_DEFAULT_MS
            << " max_ms=" << game_develop_autopilot::GDA_DISPATCH_WAIT_MAX_MS
            << " game_max_ms=" << game_develop_autopilot::GDA_MAX_GAME_OP_TIMEOUT_MS
            << std::endl;
  EXPECT_EQ(game_develop_autopilot::GDA_DISPATCH_WAIT_DEFAULT_MS, 27000);
  EXPECT_EQ(game_develop_autopilot::GDA_DISPATCH_WAIT_MAX_MS, 29000);
}
