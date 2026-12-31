#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <string>
#include <thread>
#include <vector>

#include "core/transport/ipc_framing.hpp"
#include "core/transport/ipc_transport.hpp"
#include "support/source_tree.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <csignal>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

#ifndef _WIN32
struct IgnoreSigpipe {
  IgnoreSigpipe() { std::signal(SIGPIPE, SIG_IGN); }
};
const IgnoreSigpipe g_ignore_sigpipe;
#endif

#ifdef _WIN32
using test_socket = SOCKET;
constexpr test_socket kInvalidTestSocket = INVALID_SOCKET;
void close_test_socket(test_socket socket) { closesocket(socket); }
#else
using test_socket = int;
constexpr test_socket kInvalidTestSocket = -1;
void close_test_socket(test_socket socket) { ::close(socket); }
#endif

fs::path short_socket(const char *name) {
#ifdef _WIN32
  fs::path base = fs::current_path();
  if (base.filename() == "tests") {
    base = base.parent_path().parent_path().parent_path();
  }
  const std::wstring wide = base.wstring();
  const DWORD required = GetShortPathNameW(wide.c_str(), nullptr, 0);
  if (required > 0) {
    std::wstring short_path(required, L'\0');
    const DWORD written = GetShortPathNameW(
        wide.c_str(), short_path.data(), static_cast<DWORD>(short_path.size()));
    if (written > 0 && written < short_path.size()) {
      short_path.resize(written);
      base = fs::path(short_path);
    }
  }
#else
  const fs::path base = fs::temp_directory_path();
#endif
  const fs::path path = base / name;
  std::error_code ec;
  fs::remove(path, ec);
  return path;
}

test_socket connect_tcp(int port) {
#ifdef _WIN32
  WSADATA data;
  WSAStartup(MAKEWORD(2, 2), &data);
#endif
  const test_socket socket = ::socket(AF_INET, SOCK_STREAM, 0);
  if (socket == kInvalidTestSocket) {
    return kInvalidTestSocket;
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<unsigned short>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(socket, reinterpret_cast<sockaddr *>(&address),
                sizeof(address)) != 0) {
    close_test_socket(socket);
    return kInvalidTestSocket;
  }
#ifdef _WIN32
  DWORD timeout = 3000;
  setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
             reinterpret_cast<const char *>(&timeout), sizeof(timeout));
#else
  timeval timeout{};
  timeout.tv_sec = 3;
  setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif
  return socket;
}

bool bind_tcp_with_reuse(int port) {
  const test_socket socket = ::socket(AF_INET, SOCK_STREAM, 0);
  if (socket == kInvalidTestSocket) {
    return false;
  }
  int reuse = 1;
#ifdef _WIN32
  const bool reuse_set = ::setsockopt(
      socket, SOL_SOCKET, SO_REUSEADDR,
      reinterpret_cast<const char *>(&reuse), sizeof(reuse)) == 0;
#else
  const bool reuse_set = ::setsockopt(socket, SOL_SOCKET, SO_REUSEADDR,
                                      &reuse, sizeof(reuse)) == 0;
#endif
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<unsigned short>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const bool bound =
      reuse_set &&
      ::bind(socket, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0;
  close_test_socket(socket);
  return bound;
}

bool send_all(test_socket socket, const std::string &data) {
  std::size_t offset = 0;
  while (offset < data.size()) {
    const int sent = ::send(socket, data.data() + offset,
                            static_cast<int>(data.size() - offset), 0);
    if (sent <= 0) {
      return false;
    }
    offset += static_cast<std::size_t>(sent);
  }
  return true;
}

void shrink_recv_buffer(test_socket socket) {
#ifdef _WIN32
  int size = 1024;
#else
  int size = 2048;
#endif
  setsockopt(socket, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char *>(&size),
             sizeof(size));
}

std::string recv_frame(test_socket socket) {
  unsigned char header[4];
  std::size_t offset = 0;
  while (offset < 4) {
    const int got = ::recv(socket, reinterpret_cast<char *>(header) + offset,
                           static_cast<int>(4 - offset), 0);
    if (got <= 0) {
      return std::string();
    }
    offset += static_cast<std::size_t>(got);
  }
  const std::uint32_t size = (static_cast<std::uint32_t>(header[0]) << 24) |
                             (static_cast<std::uint32_t>(header[1]) << 16) |
                             (static_cast<std::uint32_t>(header[2]) << 8) |
                             static_cast<std::uint32_t>(header[3]);
  std::string payload(size, '\0');
  offset = 0;
  while (offset < size) {
    const int got = ::recv(socket, payload.data() + offset,
                           static_cast<int>(size - offset), 0);
    if (got <= 0) {
      return std::string();
    }
    offset += static_cast<std::size_t>(got);
  }
  return payload;
}

} // namespace

class ScopedAdmissionEnv {
public:
  ScopedAdmissionEnv(const char *name, const std::string &value) : name_(name) {
    const char *previous = std::getenv(name);
    if (previous != nullptr) {
      previous_ = previous;
      had_previous_ = true;
    }
    set(value);
  }
  ~ScopedAdmissionEnv() {
    if (had_previous_) {
      set(previous_);
    } else {
#ifdef _WIN32
      _putenv_s(name_.c_str(), "");
#else
      unsetenv(name_.c_str());
#endif
    }
  }
  ScopedAdmissionEnv(const ScopedAdmissionEnv &) = delete;
  ScopedAdmissionEnv &operator=(const ScopedAdmissionEnv &) = delete;

private:
  void set(const std::string &value) {
#ifdef _WIN32
    _putenv_s(name_.c_str(), value.c_str());
#else
    setenv(name_.c_str(), value.c_str(), 1);
#endif
  }
  std::string name_;
  std::string previous_;
  bool had_previous_{false};
};

TEST(IpcTransportTest, RejectsEmptyPath) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  EXPECT_FALSE(transport.listen("", error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(transport.is_listening());
}

TEST(IpcTransportTest, RejectsOverlongPath) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  const std::string overlong = std::string(200, 'x');
  EXPECT_FALSE(transport.listen(overlong, error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(transport.is_listening());
}

TEST(IpcTransportTest, ListenPumpStopLifecycle) {
  const fs::path path = short_socket("i1.sock");
  std::error_code ec;
  fs::remove(path, ec);
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen(path.string(), error)) << error;
  EXPECT_TRUE(transport.is_listening());
  EXPECT_EQ(transport.bound_path(), path.string());
  transport.pump();
  EXPECT_EQ(transport.connection_count(), 0u);
  transport.stop();
  EXPECT_FALSE(transport.is_listening());
  EXPECT_TRUE(transport.bound_path().empty());
  fs::remove(path, ec);
}

TEST(IpcTransportTest, SecondListenIsRejected) {
  const fs::path path = short_socket("i2.sock");
  std::error_code ec;
  fs::remove(path, ec);
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen(path.string(), error)) << error;
  std::string second_error;
  EXPECT_FALSE(transport.listen(path.string(), second_error));
  EXPECT_NE(second_error.find("already listening"), std::string::npos);
  transport.stop();
  fs::remove(path, ec);
}

TEST(IpcTransportTest, StopWithoutListenIsSafe) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  transport.stop();
  transport.pump();
  EXPECT_FALSE(transport.is_listening());
  EXPECT_EQ(transport.connection_count(), 0u);
}

TEST(IpcTransportTest, StopReleasesHandlersBeforeNextListen) {
  int closed = 0;
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  for (int cycle = 0; cycle < 2; ++cycle) {
    std::string error;
    ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "test-token", error))
        << error;
    if (cycle == 0) {
      transport.set_connection_close_handler(
          [&](std::uint64_t) { ++closed; });
    }
    const test_socket socket = connect_tcp(transport.port());
    ASSERT_NE(socket, kInvalidTestSocket);
    transport.pump();
    EXPECT_EQ(transport.connection_count(), 1u);
    transport.stop();
    close_test_socket(socket);
    transport.pump();
    EXPECT_EQ(closed, 1);
  }
}

TEST(IpcTransportTest, TcpListenAssignsRandomPort) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "test-token", error))
      << error;
  EXPECT_TRUE(transport.is_listening());
  EXPECT_EQ(transport.kind(), "tcp");
  EXPECT_EQ(transport.host(), "127.0.0.1");
  EXPECT_GT(transport.port(), 0);
  EXPECT_TRUE(transport.bound_path().empty());
  transport.pump();
  transport.stop();
  EXPECT_FALSE(transport.is_listening());
  EXPECT_EQ(transport.port(), 0);
}

TEST(IpcTransportTest, TcpListenRejectsPortHijackWithReuse) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "test-token", error))
      << error;
  EXPECT_FALSE(bind_tcp_with_reuse(transport.port()));
  transport.stop();
}

TEST(IpcTransportTest, TcpListenRejectsNonLoopbackHost) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  EXPECT_FALSE(transport.listen_tcp("0.0.0.0", 0, "test-token", error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(transport.is_listening());
}

TEST(IpcTransportTest, RejectsWrongTokenAndAcceptsCorrectToken) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "secret-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id,
                                 const std::string &) {
    handled.fetch_add(1);
    transport.queue_line(connection_id,
                         "{\"v\":1,\"kind\":\"response\",\"id\":\"7\",\"status\":\"ok\"}");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket rejected = connect_tcp(transport.port());
  ASSERT_NE(rejected, kInvalidTestSocket);
  const std::string bad_request =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(
          "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\","
          "\"params\":{\"gda_token\":\"wrong\"}}");
  ASSERT_TRUE(send_all(rejected, bad_request));
  const std::string bad_response = recv_frame(rejected);
  close_test_socket(rejected);
  EXPECT_NE(bad_response.find("\"error\":7"), std::string::npos) << bad_response;

  const test_socket accepted = connect_tcp(transport.port());
  ASSERT_NE(accepted, kInvalidTestSocket);
  const std::string good_request =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(
          "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-2\","
          "\"params\":{\"gda_token\":\"secret-token\"}}");
  ASSERT_TRUE(send_all(accepted, good_request));
  const std::string good_response = recv_frame(accepted);
  close_test_socket(accepted);
  EXPECT_NE(good_response.find("\"kind\":\"auth_response\""), std::string::npos)
      << good_response;
  EXPECT_NE(good_response.find("\"status\":\"ok\""), std::string::npos)
      << good_response;

  running.store(false);
  pump.join();
  transport.stop();
  EXPECT_EQ(handled.load(), 0);
}


TEST(IpcTransportTest, ProgramRunWithoutAuthIsNotDispatched) {
  const auto request = gda_test::read_source("tests/contract/fixtures/program_run.json");
  ASSERT_FALSE(request.empty());
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "auth-required-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t, const std::string &) {
    handled.fetch_add(1);
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const auto frame = game_develop_autopilot::ipc_framing::encode_length_prefixed(request);
  ASSERT_TRUE(send_all(socket, frame));
  const std::string response = recv_frame(socket);
  close_test_socket(socket);
  EXPECT_NE(response.find("\"kind\":\"auth_response\""), std::string::npos)
      << response;
  EXPECT_NE(response.find("\"status\":\"error\""), std::string::npos)
      << response;
  EXPECT_EQ(handled.load(), 0);

  running.store(false);
  pump.join();
  transport.stop();
}

TEST(IpcTransportTest, AuthFrameAndRequestInSamePumpAreDispatched) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "secret-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id, const std::string &) {
    handled.fetch_add(1);
    transport.queue_line(connection_id,
                         "{\"v\":1,\"kind\":\"response\",\"id\":\"req-1\",\"status\":\"ok\"}");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string auth =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(
          "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\",\"params\":{\"gda_token\":\"secret-token\"}}");
  const std::string request =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(
          "{\"v\":1,\"kind\":\"request\",\"id\":\"req-1\",\"method\":\"hello\"}");
  ASSERT_TRUE(send_all(socket, auth + request));
  for (int attempt = 0; attempt < 400 && handled.load() == 0; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_GE(handled.load(), 1);
  close_test_socket(socket);
  running.store(false);
  pump.join();
  transport.stop();
}

TEST(IpcTransportTest, AuthFrameAndLargeRequestInSameWriteAreDispatched) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "pipe-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  std::atomic<std::size_t> largest{0};
  transport.set_line_handler([&](std::uint64_t connection_id, const std::string &frame) {
    const std::size_t previous = largest.load();
    if (frame.size() > previous) largest.store(frame.size());
    handled.fetch_add(1);
    transport.queue_line(connection_id, "large-dispatch-ok");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string auth = framing::encode_length_prefixed(
      R"({"v":1,"kind":"auth","id":"auth-1","params":{"gda_token":"pipe-token"}})");
  std::string request_text =
      R"({"v":1,"kind":"request","id":"req-1","method":"program.run","params":[)";
  request_text.push_back('"');
  request_text.append(20000, 'n');
  request_text.push_back('"');
  request_text += R"(]})";
  ASSERT_GT(request_text.size(), framing::kMaxUnauthenticatedFrameBytes);
  ASSERT_TRUE(send_all(socket, auth + framing::encode_length_prefixed(request_text)));
  for (int attempt = 0; attempt < 400 && handled.load() == 0; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_GE(handled.load(), 1);
  EXPECT_GE(largest.load(), request_text.size());
  const std::string auth_response = recv_frame(socket);
  EXPECT_NE(auth_response.find(R"("status":"ok")"), std::string::npos) << auth_response;
  EXPECT_EQ(recv_frame(socket), "large-dispatch-ok");
  EXPECT_EQ(transport.stats().unauthenticated_rejected, 0u);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, OversizedUnauthenticatedFrameIsRejectedWithoutDispatch) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "reject-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t, const std::string &) {
    handled.fetch_add(1);
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  std::string payload =
      R"({"v":1,"kind":"request","id":"big","params":[)";
  payload.push_back('"');
  payload.append(12000, 'x');
  payload.push_back('"');
  payload += R"(]})";
  ASSERT_GT(payload.size(), framing::kMaxUnauthenticatedFrameBytes);
  const std::uint64_t before = transport.stats().unauthenticated_rejected;
  ASSERT_TRUE(send_all(socket, framing::encode_length_prefixed(payload)));
  for (int attempt = 0;
       attempt < 400 && transport.stats().unauthenticated_rejected <= before;
       ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_GT(transport.stats().unauthenticated_rejected, before);
  EXPECT_EQ(handled.load(), 0);
  EXPECT_EQ(transport.stats().parse_attempts, 0u);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, CoalescedAuthAndMultipleRequestsAreDispatchedInOrder) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "coalesce-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  std::atomic<std::size_t> largest{0};
  transport.set_line_handler([&](std::uint64_t connection_id, const std::string &frame) {
    const std::size_t previous = largest.load();
    if (frame.size() > previous) largest.store(frame.size());
    const int index = handled.fetch_add(1) + 1;
    transport.queue_line(connection_id, "resp-" + std::to_string(index));
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string auth = framing::encode_length_prefixed(
      R"({"v":1,"kind":"auth","id":"auth-1","params":{"gda_token":"coalesce-token"}})");
  const std::string first =
      framing::encode_length_prefixed(R"({"v":1,"kind":"request","id":"r1","method":"hello"})");
  std::string big_text = R"({"v":1,"kind":"request","id":"r2","method":"program.run","params":[)";
  big_text.push_back('"');
  big_text.append(12000, 'y');
  big_text.push_back('"');
  big_text += R"(]})";
  const std::string third =
      framing::encode_length_prefixed(R"({"v":1,"kind":"request","id":"r3","method":"hello"})");
  ASSERT_TRUE(send_all(socket, auth + first +
                                     framing::encode_length_prefixed(big_text) + third));
  for (int attempt = 0; attempt < 400 && handled.load() < 3; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_EQ(handled.load(), 3);
  EXPECT_GE(largest.load(), big_text.size());
  EXPECT_NE(recv_frame(socket).find(R"("status":"ok")"), std::string::npos);
  EXPECT_EQ(recv_frame(socket), "resp-1");
  EXPECT_EQ(recv_frame(socket), "resp-2");
  EXPECT_EQ(recv_frame(socket), "resp-3");

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, WrongTokenFollowedByLargeRequestIsRejectedWithoutDispatch) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string error;
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "right-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t, const std::string &) {
    handled.fetch_add(1);
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  std::string large_text = R"({"v":1,"kind":"request","id":"r","method":"program.run","params":[)";
  large_text.push_back('"');
  large_text.append(12000, 'z');
  large_text.push_back('"');
  large_text += R"(]})";
  const std::string wrong = framing::encode_length_prefixed(
      R"({"v":1,"kind":"auth","id":"auth-1","params":{"gda_token":"wrong"}})");
  ASSERT_TRUE(send_all(socket, wrong + framing::encode_length_prefixed(large_text)));
  EXPECT_NE(recv_frame(socket).find(R"("status":"error")"), std::string::npos);
  EXPECT_EQ(handled.load(), 0);
  EXPECT_GE(transport.stats().unauthenticated_rejected, 1u);
  const std::uint64_t closed_before = transport.stats().closed;
  for (int attempt = 0;
       attempt < 700 && transport.stats().closed <= closed_before; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT_GT(transport.stats().closed, closed_before);
  EXPECT_EQ(handled.load(), 0);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, AuthFailureBackoffAndAttemptLimitCloseConnection) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  ScopedAdmissionEnv backoff_env("GDA_IPC_AUTH_FAILURE_BACKOFF_MS", "100");
  std::string error;
  ASSERT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         std::chrono::milliseconds(100), error))
      << error;
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "right-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t, const std::string &) {
    handled.fetch_add(1);
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  for (int attempt = 1; attempt <= 3; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    const std::string frame = framing::encode_length_prefixed(
        R"({"v":1,"kind":"auth","id":"auth-2","params":{"gda_token":"wrong"}})");
    ASSERT_TRUE(send_all(socket, frame));
    EXPECT_NE(recv_frame(socket).find(R"("status":"error")"), std::string::npos);
  }
  const std::uint64_t closed_before = transport.stats().closed;
  for (int attempt = 0;
       attempt < 400 && transport.stats().closed <= closed_before; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT_GT(transport.stats().closed, closed_before);
  EXPECT_EQ(handled.load(), 0);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
  ScopedAdmissionEnv restore("GDA_IPC_AUTH_FAILURE_BACKOFF_MS", "1000");
  std::string restore_error;
  EXPECT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, restore_error))
      << restore_error;
}

TEST(IpcTransportTest, ThreeConnectionsWithinLimitAllAuthenticateAndRespond) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string error;
  ASSERT_TRUE(ipc::load_admission_limits(4, ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, error))
      << error;
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "multi-token", error)) << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id, const std::string &) {
    handled.fetch_add(1);
    transport.queue_line(connection_id, "multi-ok");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  std::vector<test_socket> sockets;
  for (int index = 0; index < 4; ++index) {
    sockets.push_back(connect_tcp(transport.port()));
    ASSERT_NE(sockets.back(), kInvalidTestSocket);
  }
  for (int index = 0; index < 4; ++index) {
    const std::string id = std::to_string(index + 1);
    const std::string auth = framing::encode_length_prefixed(
        R"({"v":1,"kind":"auth","id":"auth-)" + id + R"(","params":{"gda_token":"multi-token"}})");
    const std::string request = framing::encode_length_prefixed(
        R"({"v":1,"kind":"request","id":"r-)" + id + R"(","method":"hello"})");
    ASSERT_TRUE(send_all(sockets[index], auth + request));
  }
  for (int attempt = 0; attempt < 600 && handled.load() < 4; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_EQ(handled.load(), 4);
  for (test_socket socket : sockets) {
    EXPECT_NE(recv_frame(socket).find(R"("status":"ok")"), std::string::npos);
    EXPECT_EQ(recv_frame(socket), "multi-ok");
  }

  running.store(false);
  pump.join();
  for (test_socket socket : sockets) close_test_socket(socket);
  transport.stop();
  std::string restore_error;
  ASSERT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, restore_error))
      << restore_error;
}

TEST(IpcTransportTest, DefaultUnauthenticatedLimitRejectsThirdHandshake) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string limit_error;
  ASSERT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, limit_error))
      << limit_error;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "limit-token", error)) << error;
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id, const std::string &) {
    handled.fetch_add(1);
    transport.queue_line(connection_id, "limit-ok");
  });

  const test_socket first = connect_tcp(transport.port());
  const test_socket second = connect_tcp(transport.port());
  const test_socket third = connect_tcp(transport.port());
  ASSERT_NE(first, kInvalidTestSocket);
  ASSERT_NE(second, kInvalidTestSocket);
  ASSERT_NE(third, kInvalidTestSocket);
  transport.pump();
  EXPECT_EQ(transport.connection_count(), ipc::max_unauthenticated_connections());
  EXPECT_GE(transport.stats().unauthenticated_rejected, 1u);

  const std::string auth = framing::encode_length_prefixed(
      R"({"v":1,"kind":"auth","id":"auth-1","params":{"gda_token":"limit-token"}})");
  const std::string request =
      framing::encode_length_prefixed(R"({"v":1,"kind":"request","id":"r","method":"hello"})");
  ASSERT_TRUE(send_all(first, auth + request));
  ASSERT_TRUE(send_all(second, auth + request));
  transport.pump();
  EXPECT_EQ(handled.load(), 2);
  EXPECT_NE(recv_frame(first).find(R"("status":"ok")"), std::string::npos);
  EXPECT_EQ(recv_frame(first), "limit-ok");
  EXPECT_NE(recv_frame(second).find(R"("status":"ok")"), std::string::npos);
  EXPECT_EQ(recv_frame(second), "limit-ok");

  close_test_socket(first);
  close_test_socket(second);
  close_test_socket(third);
  transport.stop();
}

TEST(IpcTransportTest, InFlightLimitRejectsSeventeenthRequest) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  for (std::size_t index = 0; index < ipc::kMaxIpcInFlight; ++index) {
    EXPECT_TRUE(transport.acquire_in_flight());
  }
  EXPECT_FALSE(transport.acquire_in_flight());
  for (std::size_t index = 0; index < ipc::kMaxIpcInFlight; ++index) {
    transport.release_in_flight();
  }
  EXPECT_TRUE(transport.acquire_in_flight());
  transport.release_in_flight();
}

TEST(IpcTransportTest, RejectsEmptyTokenOnTcpListen) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  EXPECT_FALSE(transport.listen_tcp("127.0.0.1", 0, "", error));
  EXPECT_NE(error.find("token"), std::string::npos);
  EXPECT_FALSE(transport.is_listening());
}

TEST(IpcTransportTest, RejectsEmptyTokenOnUnixListen) {
  const fs::path path = short_socket("i-empty-token.sock");
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  EXPECT_FALSE(transport.listen_unix(path.string(), "", error));
  EXPECT_NE(error.find("token"), std::string::npos);
  EXPECT_FALSE(transport.is_listening());
}

TEST(IpcTransportTest, RejectsMissingTokenInInitialize) {
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "real-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id,
                                 const std::string &) {
    handled.fetch_add(1);
    transport.queue_line(connection_id,
                         "{\"v\":1,\"kind\":\"response\",\"id\":\"9\",\"status\":\"ok\"}");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string request =
      game_develop_autopilot::ipc_framing::encode_length_prefixed(
          "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-3\","
          "\"params\":{}}");
  ASSERT_TRUE(send_all(socket, request));
  const std::string response = recv_frame(socket);
  close_test_socket(socket);
  EXPECT_NE(response.find("\"error\":7"), std::string::npos) << response;

  running.store(false);
  pump.join();
  transport.stop();
  EXPECT_EQ(handled.load(), 0);
}

TEST(IpcTransportTest, SlowReaderIsDisconnectedWithoutAffectingOtherConnections) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "slow-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<std::uint64_t> slow_id{0};
  std::atomic<std::uint64_t> fast_id{0};
  std::atomic<int> fast_handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id,
                                 const std::string &frame) {
    if (frame.find("\"method\":\"slow\"") != std::string::npos) {
      slow_id.store(connection_id);
      return;
    }
    if (frame.find("\"method\":\"fast\"") != std::string::npos) {
      fast_id.store(connection_id);
      transport.queue_line(connection_id, "fast-ok");
      fast_handled.fetch_add(1);
      return;
    }
    const std::uint64_t known_slow = slow_id.load();
    if (known_slow == 0) {
      slow_id.store(connection_id);
    } else if (fast_id.load() == 0) {
      fast_id.store(connection_id);
      transport.queue_line(connection_id, "fast-ok");
      fast_handled.fetch_add(1);
    }
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const std::string init =
      "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\","
      "\"params\":{\"gda_token\":\"slow-token\"}}";
  const test_socket slow = connect_tcp(transport.port());
  ASSERT_NE(slow, kInvalidTestSocket);
  shrink_recv_buffer(slow);
  const test_socket fast = connect_tcp(transport.port());
  ASSERT_NE(fast, kInvalidTestSocket);
  ASSERT_TRUE(send_all(slow, game_develop_autopilot::ipc_framing::encode_length_prefixed(init)));
  const std::string fast_init =
      "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-2\","
      "\"params\":{\"gda_token\":\"slow-token\"}}";
  ASSERT_TRUE(send_all(fast, game_develop_autopilot::ipc_framing::encode_length_prefixed(fast_init)));
  recv_frame(slow);
  recv_frame(fast);
  ASSERT_TRUE(send_all(slow, game_develop_autopilot::ipc_framing::encode_length_prefixed(
                                 "{\"id\":1,\"method\":\"slow\"}")));
  ASSERT_TRUE(send_all(fast, game_develop_autopilot::ipc_framing::encode_length_prefixed(
                                 "{\"id\":2,\"method\":\"fast\"}")));
  for (int attempt = 0; attempt < 200 && (slow_id.load() == 0 || fast_id.load() == 0);
       ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  ASSERT_NE(slow_id.load(), 0u);
  ASSERT_NE(fast_id.load(), 0u);
  ASSERT_TRUE(send_all(slow, game_develop_autopilot::ipc_framing::encode_length_prefixed(
                                "{\"id\":3,\"method\":\"slow\"}")));
  ASSERT_TRUE(send_all(fast, game_develop_autopilot::ipc_framing::encode_length_prefixed(
                                "{\"id\":4,\"method\":\"fast\"}")));
  for (int attempt = 0; attempt < 200 && fast_handled.load() < 2; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_GE(fast_handled.load(), 2);
  EXPECT_EQ(recv_frame(fast), "fast-ok");

  const std::string payload(256 * 1024, 'z');
  const std::uint64_t closed_before = transport.stats().closed;
  for (int batch = 0;
       batch < 32 && transport.stats().closed == closed_before; ++batch) {
    transport.queue_line(slow_id.load(), payload);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  for (int attempt = 0;
       attempt < 200 && transport.stats().closed == closed_before; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_GT(transport.stats().closed, closed_before);

  transport.queue_line(fast_id.load(), "fast-after");
  for (int attempt = 0; attempt < 200; ++attempt) {
    const std::string frame = recv_frame(fast);
    if (frame == "fast-after") break;
  }

  running.store(false);
  pump.join();
  close_test_socket(slow);
  close_test_socket(fast);
  transport.stop();
}

TEST(IpcTransportTest, PreAuthOversizeFrameRejectedWithoutParse) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "quota-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t, const std::string &) {
    handled.fetch_add(1);
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string padding(4 * 1024 * 1024, 'x');
  const std::string frame = "{\"id\":1,\"params\":{\"gda_token\":\"" +
                            padding + "\"}}";
  const std::uint64_t observed_before =
      transport.stats().unauthenticated_rejected;
  send_all(socket,
           game_develop_autopilot::ipc_framing::encode_length_prefixed(frame));
  const std::uint64_t reject_deadline = observed_before + 1;
  for (int attempt = 0;
       attempt < 400 && transport.stats().unauthenticated_rejected < reject_deadline;
       ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  EXPECT_GE(transport.stats().unauthenticated_rejected, reject_deadline);
  EXPECT_EQ(transport.stats().parse_attempts, 0u);
  EXPECT_EQ(handled.load(), 0);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, PreAuthFrameAtUnauthLimitIsAccepted) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "edge-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id,
                                 const std::string &) {
    handled.fetch_add(1);
    transport.queue_line(connection_id, "ok");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string prefix =
      "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\","
      "\"params\":{\"pad\":\"";
  const std::string middle = "\",\"gda_token\":\"edge-token\"}}";
  const std::size_t padding_size =
      game_develop_autopilot::ipc_framing::kMaxUnauthenticatedFrameBytes -
      prefix.size() - middle.size();
  const std::string frame =
      prefix + std::string(padding_size, 'a') + middle;
  ASSERT_EQ(frame.size(),
            game_develop_autopilot::ipc_framing::kMaxUnauthenticatedFrameBytes);
  ASSERT_TRUE(send_all(socket,
                       game_develop_autopilot::ipc_framing::encode_length_prefixed(frame)));
  const std::string response = recv_frame(socket);
  EXPECT_NE(response.find("\"auth_response\""), std::string::npos) << response;
  EXPECT_EQ(handled.load(), 0);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, AuthenticatedConnectionAcceptsLargeFrame) {
  auto large = gda_test::read_source("tests/contract/fixtures/program_run.json");
  ASSERT_FALSE(large.empty());
  large.append(200 * 1024, ' ');
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "large-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t connection_id,
                                 const std::string &frame) {
    handled.fetch_add(1);
    if (frame.size() > 100000) {
      transport.queue_line(connection_id, "large-ok");
    } else {
      transport.queue_line(connection_id, "init-ok");
    }
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string init =
      "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\","
      "\"params\":{\"gda_token\":\"large-token\"}}";
  ASSERT_TRUE(send_all(socket,
                       game_develop_autopilot::ipc_framing::encode_length_prefixed(init)));
  EXPECT_NE(recv_frame(socket).find("\"auth_response\""), std::string::npos);

  ASSERT_TRUE(send_all(socket,
                       game_develop_autopilot::ipc_framing::encode_length_prefixed(large)));
  EXPECT_EQ(recv_frame(socket), "large-ok");
  EXPECT_EQ(handled.load(), 1);
  EXPECT_EQ(transport.stats().unauthenticated_rejected, 0u);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}


TEST(IpcTransportTest, SilentConnectionsDoNotBlockValidHandshake) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ScopedAdmissionEnv handshake_env("GDA_IPC_HANDSHAKE_TIMEOUT_MS", "200");
  std::string error;
  ASSERT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         std::chrono::milliseconds(200),
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, error))
      << error;
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "admission-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  std::atomic<std::uint64_t> accepted_id{0};
  transport.set_line_handler([&](std::uint64_t connection_id,
                                 const std::string &) {
    accepted_id.store(connection_id);
    handled.fetch_add(1);
    transport.queue_line(connection_id, "handshake-ok");
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  std::vector<test_socket> silent;
  for (int i = 0; i < 8; ++i) {
    silent.push_back(connect_tcp(transport.port()));
    ASSERT_NE(silent.back(), kInvalidTestSocket);
  }
  for (int attempt = 0; attempt < 600 &&
       transport.stats().unauthenticated_rejected < 8; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT_GE(transport.stats().unauthenticated_rejected, 8u);
  EXPECT_LE(transport.connection_count(), ipc::max_unauthenticated_connections());
  EXPECT_EQ(handled.load(), 0);

  const test_socket valid = connect_tcp(transport.port());
  ASSERT_NE(valid, kInvalidTestSocket);
  const std::string init =
      "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\","
      "\"params\":{\"gda_token\":\"admission-token\"}}";
  ASSERT_TRUE(send_all(valid,
                       game_develop_autopilot::ipc_framing::encode_length_prefixed(init)));
  EXPECT_NE(recv_frame(valid).find("\"auth_response\""), std::string::npos);
  ASSERT_TRUE(send_all(valid, game_develop_autopilot::ipc_framing::encode_length_prefixed(
                                 "{\"id\":2,\"method\":\"ping\"}")));
  EXPECT_EQ(recv_frame(valid), "handshake-ok");
  EXPECT_EQ(handled.load(), 1);
  EXPECT_NE(accepted_id.load(), 0u);

  running.store(false);
  pump.join();
  close_test_socket(valid);
  for (test_socket socket : silent) {
    close_test_socket(socket);
  }
  transport.stop();
}

TEST(IpcTransportTest, UnauthenticatedConnectionsCloseAfterDeadline) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ScopedAdmissionEnv handshake_env("GDA_IPC_HANDSHAKE_TIMEOUT_MS", "200");
  std::string error;
  ASSERT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         std::chrono::milliseconds(200),
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, error))
      << error;
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "deadline-token", error))
      << error;
  std::atomic<bool> running{true};
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket first = connect_tcp(transport.port());
  ASSERT_NE(first, kInvalidTestSocket);
  const test_socket second = connect_tcp(transport.port());
  ASSERT_NE(second, kInvalidTestSocket);
  for (int attempt = 0; attempt < 300 && transport.connection_count() < 2;
       ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  ASSERT_EQ(transport.connection_count(), 2u);
  const std::uint64_t closed_before = transport.stats().closed;
  for (int attempt = 0; attempt < 600 &&
       transport.stats().closed < closed_before + 2; ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT_GE(transport.stats().closed, closed_before + 2);
  EXPECT_GE(transport.stats().unauthenticated_rejected, 2u);
  EXPECT_EQ(transport.connection_count(), 0u);

  running.store(false);
  pump.join();
  close_test_socket(first);
  close_test_socket(second);
  transport.stop();
  ScopedAdmissionEnv restore("GDA_IPC_HANDSHAKE_TIMEOUT_MS", "5000");
  std::string restore_error;
  EXPECT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff,
                                         restore_error))
      << restore_error;
}

TEST(IpcTransportTest, EmptyTokenCannotAuthenticateOrListen) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  EXPECT_FALSE(transport.listen_tcp("127.0.0.1", 0, "", error));
  EXPECT_NE(error.find("token"), std::string::npos);
  EXPECT_FALSE(transport.is_listening());
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "nonempty-token", error))
      << error;
  std::atomic<bool> running{true};
  std::atomic<int> handled{0};
  transport.set_line_handler([&](std::uint64_t, const std::string &) {
    handled.fetch_add(1);
  });
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });

  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  const std::string empty_token =
      "{\"v\":1,\"kind\":\"auth\",\"id\":\"auth-1\","
      "\"params\":{\"gda_token\":\"\"}}";
  ASSERT_TRUE(send_all(socket,
                       game_develop_autopilot::ipc_framing::encode_length_prefixed(
                           empty_token)));
  EXPECT_NE(recv_frame(socket).find("\"error\":7"), std::string::npos);
  EXPECT_EQ(handled.load(), 0);

  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
}

TEST(IpcTransportTest, AdmissionLimitsRejectOutOfRangeOverrides) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string error;
  EXPECT_FALSE(ipc::load_admission_limits(0, ipc::kIpcHandshakeTimeout,
                                          ipc::kMaxAuthFailuresPerConnection,
                                          ipc::kAuthFailureBackoff, error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                          std::chrono::milliseconds(99),
                                          ipc::kMaxAuthFailuresPerConnection,
                                          ipc::kAuthFailureBackoff, error));
  EXPECT_FALSE(error.empty());
  EXPECT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, error));
  EXPECT_EQ(ipc::max_unauthenticated_connections(),
            ipc::kMaxUnauthenticatedConnections);
  EXPECT_EQ(ipc::handshake_timeout(), ipc::kIpcHandshakeTimeout);
  EXPECT_EQ(ipc::max_auth_failure_attempts(),
            ipc::kMaxAuthFailuresPerConnection);
  EXPECT_EQ(ipc::auth_failure_backoff(), ipc::kAuthFailureBackoff);
}

TEST(IpcTransportTest, EnvOverridesCannotRelaxContractLimits) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string error;
  const char *const admission_names[] = {
      "GDA_IPC_UNAUTH_CONNECTIONS", "GDA_IPC_HANDSHAKE_TIMEOUT_MS",
      "GDA_IPC_AUTH_FAILURE_ATTEMPTS", "GDA_IPC_AUTH_FAILURE_BACKOFF_MS"};
  const char *const admission_values[] = {"8", "60000", "10", "100"};
  for (std::size_t index = 0; index < 4; ++index) {
    ScopedAdmissionEnv env(admission_names[index], admission_values[index]);
    EXPECT_FALSE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                            ipc::kIpcHandshakeTimeout,
                                            ipc::kMaxAuthFailuresPerConnection,
                                            ipc::kAuthFailureBackoff, error))
        << admission_names[index];
    EXPECT_FALSE(error.empty());
  }
  const char *const frame_names[] = {"GDA_IPC_UNAUTH_FRAME_BYTES",
                                     "GDA_IPC_AUTH_FRAME_BYTES"};
  const char *const frame_values[] = {"65536", "16777216"};
  for (std::size_t index = 0; index < 2; ++index) {
    ScopedAdmissionEnv env(frame_names[index], frame_values[index]);
    EXPECT_FALSE(framing::load_frame_limits(
        framing::kMaxUnauthenticatedFrameBytes, framing::kMaxFrameBytes, error))
        << frame_names[index];
    EXPECT_FALSE(error.empty());
  }
  EXPECT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, error)) << error;
  EXPECT_EQ(ipc::auth_failure_backoff(), ipc::kAuthFailureBackoff);
  EXPECT_TRUE(framing::load_frame_limits(framing::kMaxUnauthenticatedFrameBytes,
                                         framing::kMaxFrameBytes, error)) << error;
  EXPECT_EQ(framing::max_frame_bytes(true), framing::kMaxFrameBytes);
}

TEST(IpcFramingTest, UnauthenticatedLimitHasAHandshakeCeiling) {
  namespace ipc = game_develop_autopilot::ipc_framing;
  std::string error;
  EXPECT_FALSE(ipc::load_frame_limits(1024 * 1024, ipc::kMaxFrameBytes, error));
  EXPECT_NE(error.find("below the authenticated frame limit"), std::string::npos);
  EXPECT_TRUE(ipc::load_frame_limits(ipc::kMaxUnauthenticatedFrameBytes,
                                     ipc::kMaxFrameBytes, error));
}

TEST(IpcFramingTest, EnvOverrideRejectsInvalidLimits) {
  namespace ipc = game_develop_autopilot::ipc_framing;
  std::string error;
  EXPECT_FALSE(ipc::load_frame_limits(0, ipc::kMaxFrameBytes, error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(ipc::load_frame_limits(ipc::kMaxFrameBytes, 8192, error));
  EXPECT_FALSE(error.empty());
  EXPECT_TRUE(ipc::load_frame_limits(ipc::kMaxUnauthenticatedFrameBytes,
                                     ipc::kMaxFrameBytes, error));
  EXPECT_EQ(ipc::max_frame_bytes(false),
            ipc::kMaxUnauthenticatedFrameBytes);
  EXPECT_EQ(ipc::max_frame_bytes(true), ipc::kMaxFrameBytes);
}

TEST(IpcTransportTest, FullContractFrameFitsOutbox) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "full-frame-token", error)) << error;
  EXPECT_TRUE(transport.queue_line(
      1, std::string(framing::kMaxFrameBytes, 'x')));
  EXPECT_EQ(transport.stats().dropped_outbox.load(), 0u);
  transport.stop();
}

TEST(IpcTransportTest, QueueLineReportsOutboxOverflowToCaller) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "overflow-token", error)) << error;
  EXPECT_FALSE(transport.queue_line(1, std::string(ipc::kMaxIpcOutboxBytes, 'x')));
  EXPECT_EQ(transport.stats().dropped_outbox.load(), 1u);
  EXPECT_TRUE(transport.queue_line(1, "fits-after-drop"));
  EXPECT_EQ(transport.stats().dropped_outbox.load(), 1u);
  transport.stop();
}

TEST(IpcTransportTest, StatsAndStopRemainSafeAcrossThreads) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "stats-token", error)) << error;
  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  std::atomic<bool> running{true};
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
    }
  });
  std::thread reader([&]() {
    for (int i = 0; i < 500; ++i) {
      EXPECT_LE(transport.stats().unauthenticated_rejected.load(),
                std::numeric_limits<std::uint64_t>::max());
      EXPECT_GE(transport.stats().accepted.load(), 0u);
    }
  });
  reader.join();
  transport.stop();
  running.store(false);
  pump.join();
  close_test_socket(socket);
  EXPECT_FALSE(transport.is_listening());
}

TEST(IpcTransportTest, ReentrantCloseHandlerStopDoesNotInvalidateIteration) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  ipc::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "reentrant-token", error)) << error;
  std::atomic<int> closed{0};
  transport.set_connection_close_handler([&](std::uint64_t) {
    ++closed;
    transport.stop();
  });
  std::vector<test_socket> sockets;
  for (int i = 0; i < 4; ++i) {
    const test_socket socket = connect_tcp(transport.port());
    ASSERT_NE(socket, kInvalidTestSocket);
    sockets.push_back(socket);
  }
  transport.pump();
  for (test_socket socket : sockets) close_test_socket(socket);
  for (int round = 0; round < 50; ++round) transport.pump();
  EXPECT_GE(closed.load(), 1);
  transport.stop();
}

TEST(IpcTransportTest, AdmissionLimitsReloadDuringServicing) {
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string error;
  std::atomic<bool> stop{false};
  std::thread reloader([&]() {
    for (int i = 0; i < 500 && !stop.load(); ++i) {
      ASSERT_TRUE(ipc::load_admission_limits(
          2, std::chrono::milliseconds(5000), 3,
          std::chrono::milliseconds(1000), error)) << error;
      ASSERT_TRUE(ipc::load_admission_limits(
          4, std::chrono::milliseconds(2000), 5,
          std::chrono::milliseconds(500), error)) << error;
    }
  });
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "admission-token", error)) << error;
  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  for (int round = 0; round < 100; ++round) {
    transport.pump();
    EXPECT_GE(ipc::max_unauthenticated_connections(), 2u);
    EXPECT_LE(ipc::max_unauthenticated_connections(), 4u);
  }
  stop.store(true);
  reloader.join();
  transport.stop();
  close_test_socket(socket);
  ASSERT_TRUE(ipc::load_admission_limits(ipc::kMaxUnauthenticatedConnections,
                                         ipc::kIpcHandshakeTimeout,
                                         ipc::kMaxAuthFailuresPerConnection,
                                         ipc::kAuthFailureBackoff, error)) << error;
}

TEST(IpcTransportTest, PreAuthAccumulationUsesUnauthenticatedLimit) {
  namespace framing = game_develop_autopilot::ipc_framing;
  namespace ipc = game_develop_autopilot::ipc_transport;
  std::string error;
  ASSERT_TRUE(framing::load_frame_limits(1024, 16384, error)) << error;
  ipc::IpcTransport transport;
  ASSERT_TRUE(transport.listen_tcp("127.0.0.1", 0, "preauth-token", error)) << error;
  const test_socket socket = connect_tcp(transport.port());
  ASSERT_NE(socket, kInvalidTestSocket);
  std::atomic<bool> running{true};
  std::thread pump([&]() {
    while (running.load()) {
      transport.pump();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  });
  const std::string small = framing::encode_length_prefixed(std::string(900, 'a'));
  const std::string oversized = framing::encode_length_prefixed(std::string(9000, 'b'));
  ASSERT_TRUE(send_all(socket, small + oversized));
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
  while (transport.stats().unauthenticated_rejected == 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT_GE(transport.stats().unauthenticated_rejected, 1u);
  EXPECT_EQ(transport.stats().parse_attempts, 0u);
  running.store(false);
  pump.join();
  close_test_socket(socket);
  transport.stop();
  ASSERT_TRUE(framing::load_frame_limits(framing::kMaxUnauthenticatedFrameBytes,
                                         framing::kMaxFrameBytes, error)) << error;
}
