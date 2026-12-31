#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <netdb.h>
#endif

#include "platform/net.hpp"
#include "platform/platform.hpp"

namespace {

using namespace gda::cli::platform;

std::string platform_source_path(const char* name) {
  const std::string self(__FILE__);
  const std::string root = path_parent(path_parent(path_parent(self)));
  return path_join(path_join(root, "src"), path_join("cli", path_join("platform", name)));
}

std::size_t count_occurrences(const std::string& text, const std::string& needle) {
  std::size_t count = 0;
  std::size_t position = 0;
  while ((position = text.find(needle, position)) != std::string::npos) {
    ++count;
    position += needle.size();
  }
  return count;
}

}  // namespace

TEST(NetPrimitives, LoopbackRoundTripAndPeerClose) {
  net_startup();
  std::uint16_t port = 0;
  SocketHandle listener = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_listen_loopback(port, listener))) << "cannot bind loopback";
  ASSERT_GT(port, 0);

  SocketHandle client = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_connect_tcp("127.0.0.1", port, 2000, client)));

  SocketHandle server = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_accept(listener, 2000, server)));

  const std::string payload = "hello-ipc";
  ASSERT_TRUE(net_ok(net_send_all(client, payload)));

  bool readable = false;
  ASSERT_TRUE(net_ok(net_wait_readable(server, 2000, readable)));
  EXPECT_TRUE(readable);

  char buffer[64];
  std::size_t received = 0;
  ASSERT_TRUE(net_ok(net_recv(server, buffer, sizeof(buffer), received)));
  EXPECT_EQ(std::string(buffer, received), payload);

  net_close(client);
  const NetStatus closed = net_recv(server, buffer, sizeof(buffer), received);
  EXPECT_EQ(closed.error, NetError::kPeerClosed);

  net_close(server);
  net_close(listener);
  net_shutdown();
}

TEST(NetPrimitives, WaitReadableTimesOut) {
  net_startup();
  std::uint16_t port = 0;
  SocketHandle listener = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_listen_loopback(port, listener)));
  SocketHandle client = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_connect_tcp("127.0.0.1", port, 2000, client)));
  SocketHandle server = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_accept(listener, 2000, server)));

  bool readable = true;
  const NetStatus status = net_wait_readable(server, 50, readable);
  EXPECT_EQ(status.error, NetError::kTimeout);
  EXPECT_FALSE(readable);

  net_close(client);
  net_close(server);
  net_close(listener);
  net_shutdown();
}

TEST(NetPrimitives, ConnectRejectsNonLoopbackAndResolvesIpv6Loopback) {
  net_startup();
  SocketHandle handle = net_invalid_handle();
  const NetStatus remote = net_connect_tcp("192.0.2.1", 6505, 100, handle);
  EXPECT_EQ(remote.error, NetError::kResolveFailed) << remote.message;
  addrinfo hints;
  std::memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  addrinfo* results = nullptr;
  if (getaddrinfo("::1", nullptr, &hints, &results) != 0) GTEST_SKIP() << "IPv6 loopback unavailable";
  freeaddrinfo(results);
  const NetStatus v6 = net_connect_tcp("::1", 65534, 200, handle);
  EXPECT_NE(v6.error, NetError::kResolveFailed) << v6.message;
  net_shutdown();
}

TEST(NetPrimitives, ConnectionRefusedIsClassified) {
  net_startup();
  std::uint16_t port = 0;
  SocketHandle listener = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_listen_loopback(port, listener)));
  net_close(listener);

  SocketHandle client = net_invalid_handle();
  const NetStatus status = net_connect_tcp("127.0.0.1", port, 10000, client);
  EXPECT_EQ(status.error, NetError::kConnectionRefused) << status.message;
  net_close(client);
  net_shutdown();
}

TEST(NetPrimitives, PipeEndpointIsExplicitlyUnsupported) {
  SocketHandle handle = net_invalid_handle();
  const NetStatus status = net_connect_pipe("gda-test", 100, handle);
  EXPECT_EQ(status.error, NetError::kUnsupported);
  EXPECT_FALSE(status.message.empty());
}

TEST(NetContract, GuardsBlockingRestoreAndStartupSynchronization) {
  std::string posix;
  std::string win32;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("net_posix.cpp"), posix, error)) << error;
  ASSERT_TRUE(fs_read_file(platform_source_path("net_win32.cpp"), win32, error)) << error;
  EXPECT_NE(posix.find("if (!set_non_blocking(handle, false))"), std::string::npos);
  EXPECT_NE(win32.find("std::mutex g_startup_mutex"), std::string::npos);
  EXPECT_GE(count_occurrences(win32, "std::lock_guard<std::mutex>"), 2u);
  EXPECT_GE(count_occurrences(win32, "if (ioctlsocket(handle, FIONBIO, &blocking) == SOCKET_ERROR)"), 2u);
}

TEST(NetPrimitives, ConnectedSocketBlocksUntilDataArrives) {
  net_startup();
  std::uint16_t port = 0;
  SocketHandle listener = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_listen_loopback(port, listener)));
  SocketHandle client = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_connect_tcp("127.0.0.1", port, 2000, client)));
  SocketHandle server = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_accept(listener, 2000, server)));

  std::atomic<int> outcome{-1};
  std::thread reader([&] {
    char buffer[32];
    std::size_t received = 0;
    const NetStatus status = net_recv(server, buffer, sizeof(buffer), received);
    outcome.store(static_cast<int>(status.error));
  });
  sleep_millis(50);
  ASSERT_TRUE(net_ok(net_send_all(client, "x")));
  reader.join();
  EXPECT_EQ(outcome.load(), static_cast<int>(NetError::kNone));

  net_close(server);
  net_close(client);
  net_close(listener);
  net_shutdown();
}

TEST(NetPrimitives, ConcurrentStartupAndShutdownStayConsistent) {
  std::vector<std::thread> workers;
  for (int index = 0; index < 8; ++index) {
    workers.emplace_back([index] {
      for (int round = 0; round < 20; ++round) {
        if ((index + round) % 3 == 0) net_shutdown();
        else net_startup();
      }
    });
  }
  for (auto& worker : workers) worker.join();
  net_startup();
  std::uint16_t port = 0;
  SocketHandle listener = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_listen_loopback(port, listener)));
  net_close(listener);
  net_shutdown();
}

#ifdef _WIN32
TEST(NetPrimitives, ZeroCapacityRecvKeepsConnectionHealthy) {
  net_startup();
  std::uint16_t port = 0;
  SocketHandle listener = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_listen_loopback(port, listener)));
  SocketHandle client = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_connect_tcp("127.0.0.1", port, 2000, client)));
  SocketHandle server = net_invalid_handle();
  ASSERT_TRUE(net_ok(net_accept(listener, 2000, server)));
  char buffer[16];
  std::size_t received = 1;
  const NetStatus empty = net_recv(server, buffer, 0, received);
  EXPECT_EQ(empty.error, NetError::kNone);
  EXPECT_EQ(received, 0u);
  ASSERT_TRUE(net_ok(net_send_all(client, "x")));
  ASSERT_TRUE(net_ok(net_recv(server, buffer, sizeof(buffer), received)));
  EXPECT_EQ(std::string(buffer, received), "x");
  net_close(server);
  net_close(client);
  net_close(listener);
  net_shutdown();
}
#endif

TEST(NetContract, Win32StartupAndPollEventsAreClassified) {
  std::string win32;
  std::string error;
  ASSERT_TRUE(fs_read_file(platform_source_path("net_win32.cpp"), win32, error)) << error;
  EXPECT_NE(win32.find("status = make_status(NetError::kStartupFailed"), std::string::npos);
  EXPECT_NE(win32.find("POLLNVAL"), std::string::npos);
  EXPECT_NE(win32.find("POLLERR"), std::string::npos);
  EXPECT_NE(win32.find("POLLHUP"), std::string::npos);
  EXPECT_NE(win32.find("if (capacity == 0)"), std::string::npos);
#ifdef _WIN32
  net_startup();
  const SocketHandle invalid{static_cast<std::intptr_t>(123456)};
  bool readable = true;
  const NetStatus status = net_wait_readable(invalid, 10, readable);
  EXPECT_FALSE(readable);
  EXPECT_EQ(status.error, NetError::kOther);
#endif
}
