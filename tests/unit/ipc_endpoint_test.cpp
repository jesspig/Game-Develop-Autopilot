#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "core/storage/project_store.hpp"
#include "core/transport/api_token.hpp"
#include "core/transport/ipc_endpoint.hpp"

namespace {

constexpr const char *kProjectPath = "C:/projects/sample_game";
constexpr const char *kSuffix = "a1b2c3d4";
constexpr int kPid = 4242;

} // namespace

TEST(IpcEndpointTest, DerivesRunDirSocketWithNameHashPidAndSuffix) {
  const std::string hash = game_develop_autopilot::ProjectStore::project_path_hash(kProjectPath);
  const std::string path = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "sample_game", kProjectPath, "C:/gda/run", "C:/local/gda", kPid, kSuffix);
  EXPECT_NE(path.find("sample_game-" + hash + "-4242-a1b2c3d4.sock"), std::string::npos);
  EXPECT_NE(path.find("gda"), std::string::npos);
  EXPECT_LE(path.size(), game_develop_autopilot::ipc_endpoint::kMaxSocketPathChars);
}

TEST(IpcEndpointTest, DifferentPidOrSuffixProducesDifferentSocket) {
  const std::string base = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "sample_game", kProjectPath, "C:/gda/run", "C:/local/gda", kPid, kSuffix);
  const std::string other_pid = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "sample_game", kProjectPath, "C:/gda/run", "C:/local/gda", 4243, kSuffix);
  const std::string other_suffix = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "sample_game", kProjectPath, "C:/gda/run", "C:/local/gda", kPid, "deadbeef");
  EXPECT_NE(base, other_pid);
  EXPECT_NE(base, other_suffix);
}

TEST(IpcEndpointTest, LongRunDirFallsBackToHashPidAndSuffix) {
  const std::string hash = game_develop_autopilot::ProjectStore::project_path_hash(kProjectPath);
  const std::string long_run(120, 'x');
  const std::string path = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "sample_game", kProjectPath, long_run, "C:/local/gda", kPid, kSuffix);
  const std::string forward = "C:/local/gda/" + hash + "-4242-a1b2c3d4.sock";
  const std::string backward = "C:/local/gda\\" + hash + "-4242-a1b2c3d4.sock";
  EXPECT_TRUE(path == forward || path == backward);
  EXPECT_EQ(path.find("sample_game"), std::string::npos);
  EXPECT_LE(path.size(), game_develop_autopilot::ipc_endpoint::kMaxSocketPathChars);
}

TEST(IpcEndpointTest, SanitizesProjectNameAndHandlesEmpty) {
  const std::string sanitized = game_develop_autopilot::ProjectStore::sanitize_project_name("my game");
  const std::string path = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "my game", kProjectPath, "C:/gda/run", "C:/local/gda", kPid, kSuffix);
  EXPECT_NE(path.find(sanitized), std::string::npos);
  const std::string fallback_name = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "", kProjectPath, "C:/gda/run", "C:/local/gda", kPid, kSuffix);
  EXPECT_NE(fallback_name.find("project-"), std::string::npos);
  EXPECT_NE(fallback_name.find("-4242-a1b2c3d4.sock"), std::string::npos);
}

TEST(IpcEndpointTest, OverlongFallbackDirAlsoHonorsSunPathLimit) {
  const std::string long_dir(120, 'x');
  const std::string path = game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "sample_game", kProjectPath, long_dir, long_dir, kPid, kSuffix);
  EXPECT_LE(path.size(), game_develop_autopilot::ipc_endpoint::kMaxSocketPathChars);
  EXPECT_NE(path.find("-4242-a1b2c3d4.sock"), std::string::npos);
}

TEST(IpcEndpointTest, GeneratedSuffixIsEightHexCharacters) {
  const std::string suffix = game_develop_autopilot::ipc_endpoint::generate_socket_suffix();
  EXPECT_EQ(suffix.size(), game_develop_autopilot::ipc_endpoint::kSocketSuffixChars);
  for (const char ch : suffix) {
    EXPECT_TRUE((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'));
  }
}

TEST(IpcEndpointTest, InvalidSuffixNeverFallsBackToZero) {
  EXPECT_THROW(game_develop_autopilot::ipc_endpoint::derive_socket_path(
                   "sample_game", kProjectPath, "C:/gda/run", "C:/local/gda",
                   kPid, ""),
               std::invalid_argument);
  EXPECT_THROW(game_develop_autopilot::ipc_endpoint::derive_socket_path(
                   "sample_game", kProjectPath, "C:/gda/run", "C:/local/gda",
                   kPid, "zzzzzzzz"),
               std::invalid_argument);
}

TEST(IpcEndpointTest, GeneratedSuffixUsesRegisteredEntropySource) {
  using game_develop_autopilot::api_token::RandomBytesFn;
  using game_develop_autopilot::api_token::random_bytes_slot;
  using game_develop_autopilot::api_token::register_random_bytes;
  const RandomBytesFn previous = random_bytes_slot();
  register_random_bytes([](std::uint8_t *buffer, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) buffer[i] = 0xABu;
    return true;
  });
  EXPECT_EQ(game_develop_autopilot::ipc_endpoint::generate_socket_suffix(),
            "bbbbbbbb");
  register_random_bytes([](std::uint8_t *, std::size_t) { return false; });
  EXPECT_THROW(game_develop_autopilot::ipc_endpoint::generate_socket_suffix(),
               std::runtime_error);
  register_random_bytes(previous);
}
