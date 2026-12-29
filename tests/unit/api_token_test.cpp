#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include "core/transport/api_token.hpp"

namespace {

using game_develop_autopilot::api_token::constant_time_equals;
using game_develop_autopilot::api_token::generate_token;
using game_develop_autopilot::api_token::kTokenBytes;
using game_develop_autopilot::api_token::random_bytes_slot;
using game_develop_autopilot::api_token::register_random_bytes;
using game_develop_autopilot::api_token::to_hex;

struct RandomGuard {
  game_develop_autopilot::api_token::RandomBytesFn previous;
  RandomGuard() { previous = random_bytes_slot(); }
  ~RandomGuard() { register_random_bytes(previous); }
};

} // namespace

TEST(ApiTokenTest, GeneratesExpectedLengthHexToken) {
  RandomGuard guard;
  register_random_bytes(game_develop_autopilot::api_token::RandomBytesFn());
  const std::string token = generate_token();
  EXPECT_EQ(token.size(), kTokenBytes * 2);
  for (const char ch : token) {
    EXPECT_TRUE((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'));
  }
}

TEST(ApiTokenTest, GenerationFailureYieldsEmptyToken) {
  RandomGuard guard;
  register_random_bytes([](uint8_t *, size_t) { return false; });
  EXPECT_TRUE(generate_token().empty());
}

TEST(ApiTokenTest, InjectableRandomSourceProducesDeterministicToken) {
  RandomGuard guard;
  register_random_bytes([](uint8_t *buffer, size_t size) {
    for (size_t i = 0; i < size; ++i) {
      buffer[i] = static_cast<uint8_t>(i);
    }
    return true;
  });
  std::array<uint8_t, kTokenBytes> bytes{};
  for (size_t i = 0; i < kTokenBytes; ++i) {
    bytes[i] = static_cast<uint8_t>(i);
  }
  EXPECT_EQ(generate_token(), to_hex(bytes.data(), bytes.size()));
}

TEST(ApiTokenTest, ConstantTimeEqualsRejectsEmptyAndMismatched) {
  EXPECT_FALSE(constant_time_equals("", ""));
  EXPECT_FALSE(constant_time_equals("abc", ""));
  EXPECT_FALSE(constant_time_equals("", "abc"));
  EXPECT_FALSE(constant_time_equals("abc", "abd"));
  EXPECT_FALSE(constant_time_equals("abc", "abcd"));
}

TEST(ApiTokenTest, ConstantTimeEqualsAcceptsIdentical) {
  EXPECT_TRUE(constant_time_equals("secret-token", "secret-token"));
}

TEST(ApiTokenTest, RandomSlotIsNotAnExposedMutableReference) {
  static_assert(!std::is_reference_v<decltype(random_bytes_slot())>);
}

TEST(ApiTokenTest, ConcurrentRegistrationAndGenerationStayIntact) {
  RandomGuard guard;
  std::atomic<bool> stop{false};
  std::vector<std::thread> threads;
  for (int index = 0; index < 4; ++index) {
    threads.emplace_back([index, &stop]() {
      while (!stop.load(std::memory_order_relaxed)) {
        register_random_bytes([index](std::uint8_t *buffer, std::size_t size) {
          for (std::size_t i = 0; i < size; ++i) {
            buffer[i] = static_cast<std::uint8_t>(index + 1);
          }
          return true;
        });
        const std::string token = generate_token();
        EXPECT_EQ(token.size(), kTokenBytes * 2);
      }
    });
  }
  for (int index = 0; index < 4; ++index) {
    threads.emplace_back([&stop]() {
      while (!stop.load(std::memory_order_relaxed)) {
        EXPECT_EQ(generate_token().size(), kTokenBytes * 2);
      }
    });
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(80));
  stop.store(true, std::memory_order_relaxed);
  for (auto &thread : threads) thread.join();
}

TEST(ApiTokenTest, PartialProviderCannotLeakUninitializedStack) {
  RandomGuard guard;
  register_random_bytes([](std::uint8_t *buffer, std::size_t) {
    buffer[0] = 0x5Au;
    return true;
  });
  const std::string expected = "5a" + std::string((kTokenBytes - 1) * 2, '0');
  EXPECT_EQ(generate_token(), expected);
}
