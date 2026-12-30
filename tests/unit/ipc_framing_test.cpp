#include <gtest/gtest.h>

#include <atomic>
#include <string>
#include <thread>

#include "core/transport/ipc_framing.hpp"

TEST(IpcFramingTest, LengthPrefixedSingleFrameRoundTrips) {
  const std::string payload = "{\"jsonrpc\":\"2.0\",\"id\":1}";
  const std::string encoded =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(payload);
  const auto frames =
      game_develop_autopilot::ipc_framing::extract_length_prefixed(encoded);
  ASSERT_EQ(frames.frames.size(), 1u);
  EXPECT_EQ(frames.frames[0], payload);
  EXPECT_TRUE(frames.remainder.empty());
  EXPECT_FALSE(frames.overflow);
}

TEST(IpcFramingTest, LengthPrefixedStickyFramesAreSplit) {
  const std::string a = game_develop_autopilot::ipc_framing::encode_length_prefixed("a");
  const std::string b =
      game_develop_autopilot::ipc_framing::encode_length_prefixed("{\"b\":2}");
  const auto frames =
      game_develop_autopilot::ipc_framing::extract_length_prefixed(a + b);
  ASSERT_EQ(frames.frames.size(), 2u);
  EXPECT_EQ(frames.frames[0], "a");
  EXPECT_EQ(frames.frames[1], "{\"b\":2}");
  EXPECT_TRUE(frames.remainder.empty());
}

TEST(IpcFramingTest, LengthPrefixedPartialFrameStaysInRemainder) {
  const std::string encoded =
      game_develop_autopilot::ipc_framing::encode_length_prefixed("hello");
  const auto frames =
      game_develop_autopilot::ipc_framing::extract_length_prefixed(
          encoded.substr(0, encoded.size() - 2));
  EXPECT_TRUE(frames.frames.empty());
  EXPECT_EQ(frames.remainder.size(), encoded.size() - 2);
  EXPECT_FALSE(frames.overflow);
}

TEST(IpcFramingTest, LengthPrefixedOversizedFrameSetsOverflow) {
  const std::string encoded =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(std::string(64, 'z'));
  const auto frames =
      game_develop_autopilot::ipc_framing::extract_length_prefixed(encoded, 32);
  EXPECT_TRUE(frames.overflow);
  EXPECT_TRUE(frames.frames.empty());
}

TEST(IpcFramingTest, LengthPrefixedFourMebibyteFrameRoundTrips) {
  const std::string payload(4 * 1024 * 1024, 'q');
  const std::string encoded =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(payload);
  const auto frames =
      game_develop_autopilot::ipc_framing::extract_length_prefixed(encoded);
  ASSERT_EQ(frames.frames.size(), 1u);
  EXPECT_EQ(frames.frames[0].size(), payload.size());
  EXPECT_TRUE(frames.frames[0] == payload);
}

TEST(IpcFramingTest, WireBufferFitsMaximumFramePlusPrefix) {
  const std::string payload(4 * 1024 * 1024, 'q');
  const std::string encoded =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(payload);
  EXPECT_EQ(game_develop_autopilot::ipc_framing::max_wire_buffer_bytes(),
            game_develop_autopilot::ipc_framing::kMaxFrameBytes +
                game_develop_autopilot::ipc_framing::kLengthPrefixBytes);
  EXPECT_LE(encoded.size(),
            game_develop_autopilot::ipc_framing::max_wire_buffer_bytes());
}

TEST(IpcFramingTest, OverflowNextChecksOnlyTheFrameAtOffset) {
  namespace framing = game_develop_autopilot::ipc_framing;
  const std::string small = framing::encode_length_prefixed("a");
  const std::string large = framing::encode_length_prefixed(std::string(200, 'x'));
  EXPECT_FALSE(framing::framing_overflow_next(small + large, 0, 100));
  EXPECT_TRUE(framing::framing_overflow_next(small + large, small.size(), 100));
  EXPECT_FALSE(framing::framing_overflow_next(small + large, small.size(), 300));
  EXPECT_FALSE(framing::framing_overflow_next(small, small.size(), 10));
}

TEST(IpcFramingTest, ReloadPublishesBothLimitsWithoutTornConfiguration) {
  namespace framing = game_develop_autopilot::ipc_framing;
  std::atomic<bool> stop{false};
  std::atomic<int> violations{0};
  std::string error;
  std::thread reader([&]() {
    while (!stop.load(std::memory_order_relaxed)) {
      const std::pair<std::size_t, std::size_t> limits = framing::frame_limits();
      const std::size_t unauth = limits.first;
      const std::size_t auth = limits.second;
      if (unauth > auth || unauth > auth / 8) {
        violations.fetch_add(1, std::memory_order_relaxed);
      }
    }
  });
  for (int round = 0; round < 20000; ++round) {
    ASSERT_TRUE(framing::load_frame_limits(
        8192, 65536, error)) << error;
    ASSERT_TRUE(framing::load_frame_limits(
        4096, 32768, error)) << error;
  }
  stop.store(true, std::memory_order_relaxed);
  reader.join();
  EXPECT_EQ(violations.load(), 0);
  ASSERT_TRUE(framing::load_frame_limits(
      framing::kMaxUnauthenticatedFrameBytes, framing::kMaxFrameBytes, error)) << error;
}
