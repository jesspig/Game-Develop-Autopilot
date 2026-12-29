#include "runtime/debugger_time.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <ctime>
#include <string>
#include <thread>

namespace time_fmt = game_develop_autopilot::debugger_ops;

TEST(DebuggerTimeTest, FormatsLocalTmComponents) {
  std::tm ti{};
  ti.tm_hour = 9;
  ti.tm_min = 5;
  ti.tm_sec = 3;
  EXPECT_EQ(time_fmt::format_local_time(ti), "09:05:03");
}

TEST(DebuggerTimeTest, FillsCallerSuppliedTmInsteadOfProcessStatic) {
  const uint64_t fixed_ms = 1700000000123ULL;
  const time_t fixed_sec = static_cast<time_t>(fixed_ms / 1000);
  std::tm expected{};
#ifdef _WIN32
  ASSERT_EQ(localtime_s(&expected, &fixed_sec), 0);
#else
  ASSERT_NE(localtime_r(&fixed_sec, &expected), nullptr);
#endif
  std::tm scratch{};
  EXPECT_EQ(time_fmt::format_ms_time(fixed_ms, scratch),
            time_fmt::format_local_time(expected));
  EXPECT_EQ(scratch.tm_hour, expected.tm_hour);
  EXPECT_EQ(scratch.tm_min, expected.tm_min);
  EXPECT_EQ(scratch.tm_sec, expected.tm_sec);
}

TEST(DebuggerTimeTest, FormattingSurvivesConcurrentLocaltimeCalls) {
  const uint64_t fixed_ms = 1700000000123ULL;
  const time_t fixed_sec = static_cast<time_t>(fixed_ms / 1000);
  std::tm expected{};
#ifdef _WIN32
  ASSERT_EQ(localtime_s(&expected, &fixed_sec), 0);
#else
  ASSERT_NE(localtime_r(&fixed_sec, &expected), nullptr);
#endif
  const std::string expected_text = time_fmt::format_local_time(expected);

  std::atomic<bool> stop{false};
  const time_t other_sec = fixed_sec + 3600 * 5;
  std::thread interferer([&]() {
    while (!stop.load(std::memory_order_relaxed)) {
      std::tm other{};
#ifdef _WIN32
      localtime_s(&other, &other_sec);
#else
      localtime_r(&other_sec, &other);
#endif
      volatile int hour = other.tm_hour;
      (void)hour;
      std::tm *shared = localtime(&other_sec);
      volatile int shared_hour = shared ? shared->tm_hour : 0;
      (void)shared_hour;
    }
  });

  bool consistent = true;
  for (int i = 0; i < 2000; ++i) {
    if (time_fmt::format_ms_time(fixed_ms) != expected_text) {
      consistent = false;
      break;
    }
  }
  stop.store(true, std::memory_order_relaxed);
  interferer.join();
  EXPECT_TRUE(consistent);
}
