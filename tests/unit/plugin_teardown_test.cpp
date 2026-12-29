#include "plugin_teardown.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <vector>

using game_develop_autopilot::TeardownSteps;

TEST(PluginTeardownTest, OneThrowingStepDoesNotBlockRemainingCleanup) {
  std::vector<std::string> executed;
  std::vector<std::string> failures;
  TeardownSteps steps([&](const std::string &name, const std::string &error) {
    failures.push_back(name + ":" + error);
  });
  steps.run_all({
      {"queue", [&] { executed.push_back("queue"); }},
      {"server", [&] {
        executed.push_back("server");
        throw std::runtime_error("stop failed");
      }},
      {"export", [&] { executed.push_back("export"); }},
      {"dock", [&] { executed.push_back("dock"); }},
  });
  EXPECT_EQ(executed, (std::vector<std::string>{"queue", "server", "export", "dock"}));
  ASSERT_EQ(failures.size(), 1u);
  EXPECT_EQ(failures[0], "server:stop failed");
}

TEST(PluginTeardownTest, UnknownExceptionIsReportedAndCleanupContinues) {
  int completed = 0;
  std::string failure;
  TeardownSteps steps([&](const std::string &, const std::string &error) { failure = error; });
  steps.run_all({
      {"first", [&] { throw 42; }},
      {"second", [&] { ++completed; }},
  });
  EXPECT_EQ(completed, 1);
  EXPECT_EQ(failure, "unknown exception");
}
