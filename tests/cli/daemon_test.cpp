#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <thread>

#include "app/native.hpp"
#include "platform/net.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/session/daemon.hpp"

namespace {

using namespace gda::cli::platform;
using namespace gda::cli::services::session;

std::string receive(SocketHandle peer, size_t count = 0) {
  std::string bytes;
  while (bytes.size() < (count ? count : 512)) {
    bool ready = false;
    char ch;
    size_t n = 0;
    if (!net_ok(net_wait_readable(peer, 2000, ready)) || !ready ||
        !net_ok(net_recv(peer, &ch, 1, n)) || n != 1) return {};
    if (!count && ch == '\n') return bytes;
    bytes += ch;
  }
  return bytes;
}

std::string direct_frame(SocketHandle peer) {
  const auto header = receive(peer, 4);
  if (header.size() != 4) return {};
  size_t size = 0;
  for (unsigned char byte : header) size = size * 256 + byte;
  return size && size < 8192 ? receive(peer, size) : std::string();
}

std::string reply(const std::string& request) {
  const auto start = request.find(R"("id":")");
  if (start == std::string::npos) return {};
  const auto id = request.substr(start + 6, request.find('"', start + 6) - start - 6);
  return R"({"id":"r-)" + id + R"(","status":"ok","params":[{"key":"result","value":"42"}]})";
}

class DaemonTest : public testing::Test {
 protected:
  DaemonInfo info;
  SocketHandle listener = net_invalid_handle();
  std::string home, old_home, old_mode;

  void SetUp() override {
    env_get("GDA_CLI_HOME", old_home);
    env_get("GDA_DAEMON", old_mode);
    info.pid = process_current_pid();
    info.instance_id = "fixture";
    info.token = std::to_string(info.pid);
    ASSERT_TRUE(net_ok(net_listen_loopback(info.port, listener)));
    home = path_absolute("daemon-test-" + info.token + "-" + std::to_string(info.port));
    if (fs_exists(home)) {
      home.clear();
      FAIL() << "fixture path already exists";
    }
    ASSERT_TRUE(env_set("GDA_CLI_HOME", home));
    ASSERT_TRUE(env_set("GDA_DAEMON", "1"));
    ASSERT_TRUE(daemon_store_info(daemon_info_path(home), info));
  }

  void TearDown() override {
    net_close(listener);
    env_set("GDA_CLI_HOME", old_home);
    env_set("GDA_DAEMON", old_mode);
    std::string error;
    if (!home.empty()) fs_remove_tree(home, error);
  }

  void check_forwarding(std::string mode) {
    Endpoint direct;
    direct.kind = EndpointKind::kTcp;
    direct.host = "127.0.0.1";
    SocketHandle plugin = net_invalid_handle();
    ASSERT_TRUE(net_ok(net_listen_loopback(direct.port, plugin)));
    int forwarded = 0, direct_requests = 0;
    std::thread server([&] {
      SocketHandle peer = net_invalid_handle();
      ASSERT_TRUE(net_ok(net_accept(listener, 2000, peer)));
      EXPECT_EQ(receive(peer), info.token);
      if (mode == "reject") {
        EXPECT_TRUE(net_ok(net_send_all(peer, "no\n")));
      } else {
        ASSERT_TRUE(net_ok(net_send_all(peer, "ok\n")));
        const auto header = receive(peer);
        ASSERT_EQ(header.substr(0, 2), "F ");
        const auto request = receive(peer, std::stoul(header.substr(2)));
        ASSERT_NE(request.find("program.run"), std::string::npos);
        ++forwarded;
        if (mode == "reply" || mode == "slow") {
          if (mode == "slow") sleep_millis(1200);
          const auto body = reply(request);
          EXPECT_TRUE(net_ok(net_send_all(peer, "R " + std::to_string(body.size()) + "\n" + body)));
        } else if (mode == "timeout") {
          sleep_millis(250);
        } else if (mode != "disconnect") {
          EXPECT_TRUE(net_ok(net_send_all(peer, mode)));
        }
      }
      net_close(peer);
      if (net_ok(net_accept(plugin, 500, peer))) {
        EXPECT_NE(direct_frame(peer).find("auth"), std::string::npos);
        EXPECT_TRUE(net_ok(net_send_all(peer, encode_frame(R"({"kind":"auth_response","status":"ok"})"))));
        const auto request = direct_frame(peer);
        EXPECT_NE(request.find("program.run"), std::string::npos);
        ++direct_requests;
        EXPECT_TRUE(net_ok(net_send_all(peer, encode_frame(reply(request)))));
        net_close(peer);
      }
    });
    const auto call = gda::cli::app::native_call(direct, "program.run",
          {{"program", R"({"steps":[{"verb":"get","backend":"godot","ref":{"dimension":"scene","value":"."}}]})"}}, info.instance_id,
                                                  mode == "timeout" ? 100 : 2000);
    server.join();
    net_close(plugin);
    const bool success = mode == "reject" || mode == "reply" || mode == "slow";
    EXPECT_EQ(forwarded, mode == "reject" ? 0 : 1);
    EXPECT_EQ(direct_requests, mode == "reject" ? 1 : 0);
    EXPECT_EQ(forwarded + direct_requests, 1);
    EXPECT_EQ(call.ok, success);
    EXPECT_EQ(call.exit_code, success ? 0 : 2);
    EXPECT_TRUE(call.request_sent);
    if (success) EXPECT_EQ(call.result.dump_compact(), "42");
    else EXPECT_NE(call.message.find("unknown"), std::string::npos);
    RecordProperty("daemon_requests", forwarded);
    RecordProperty("direct_requests", direct_requests);
    RecordProperty("exit_code", call.exit_code);
    RecordProperty("request_sent", call.request_sent ? "true" : "false");
    RecordProperty("receipt", success ? call.result.dump_compact() : call.message);
  }
};

TEST_F(DaemonTest, DisconnectAfterWrite) { check_forwarding("disconnect"); }
TEST_F(DaemonTest, TimeoutAfterWrite) { check_forwarding("timeout"); }
TEST_F(DaemonTest, ErrorAfterWrite) { check_forwarding("E\n"); }
TEST_F(DaemonTest, TruncatedReply) { check_forwarding("R 9\n{}"); }
TEST_F(DaemonTest, RejectedHandshake) { check_forwarding("reject"); }
TEST_F(DaemonTest, ReplyWithinRequestDeadline) { check_forwarding("slow"); }
TEST_F(DaemonTest, NormalReply) { check_forwarding("reply"); }

class DaemonStop : public DaemonTest {
 protected:
  void check_stop(const std::string& mode) {
    std::string executable;
    ASSERT_TRUE(process_executable_path(executable));
    ProcessLaunch launch;
    launch.executable = path_join(path_parent(executable),
                                  path_separator() == '/' ? "gda_cli_process_helper" : "gda_cli_process_helper.exe");
    const bool exits = mode == "exit" || mode == "replace";
    launch.arguments = {"sleep", exits ? "1000" : (mode == "timeout" ? "5000" : "2000")};
    const auto child = process_launch(launch);
    ASSERT_TRUE(child.started) << child.error;
    info.pid = child.pid;
    const auto path = daemon_info_path(home);
    ASSERT_TRUE(daemon_store_info(path, info));
    ASSERT_EQ(daemon_default_info_path(), path);
    ASSERT_TRUE(process_is_alive(child.pid));
    std::string command;
    std::thread server([&] {
      SocketHandle peer = net_invalid_handle();
      ASSERT_TRUE(net_ok(net_accept(listener, 3000, peer)));
      EXPECT_EQ(receive(peer), info.token);
      if (mode == "reuse") {
        EXPECT_TRUE(net_ok(net_send_all(peer, "denied\n")));
      } else {
        ASSERT_TRUE(net_ok(net_send_all(peer, "ok\n")));
        command = receive(peer);
        EXPECT_EQ(command, "Q");
        if (mode == "replace") {
          auto next = info;
          next.token += "-new";
          EXPECT_TRUE(daemon_store_info(path, next));
        }
        EXPECT_TRUE(net_ok(net_send_all(peer, mode == "refuse" ? "denied\n" : "ok\n")));
      }
      net_close(peer);
    });
    const int code = daemon_main_command({"--gda-daemon-stop"});
    server.join();
    const bool alive = process_is_alive(child.pid);
    DaemonInfo current;
    const bool present = daemon_load_info(path, current);
    RecordProperty("command", command);
    RecordProperty("helper_alive", alive ? "true" : "false");
    RecordProperty("exit_code", code);
    RecordProperty("before", info.instance_id);
    RecordProperty("after", present ? current.instance_id : "absent");
    EXPECT_EQ(code, exits ? 0 : 2);
    EXPECT_EQ(alive, !exits);
    EXPECT_EQ(present, mode != "exit");
    if (present) EXPECT_EQ(current.token, mode == "replace" ? info.token + "-new" : info.token);
    RecordProperty("replacement_preserved", current.token == info.token + "-new" ? "true" : "false");
    int status = -1;
    if (alive) {
      EXPECT_TRUE(process_wait_for(child.pid, 6000, status));
      EXPECT_EQ(status, 0);
    }
    process_reap(child.pid);
  }
};

TEST_F(DaemonStop, ReusedPidRejectsHandshake) { check_stop("reuse"); }
TEST_F(DaemonStop, RefusedShutdown) { check_stop("refuse"); }
TEST_F(DaemonStop, AcknowledgedButStillAlive) { check_stop("timeout"); }
TEST_F(DaemonStop, AcknowledgedAndExited) { check_stop("exit"); }
TEST_F(DaemonStop, PreservesReplacementWithSamePid) { check_stop("replace"); }

TEST_F(DaemonStop, InvalidRecordIsNotReportedAsStopped) {
  const auto path = daemon_info_path(home);
  std::string error;
  ASSERT_TRUE(fs_write_file(path, "{", error));
  EXPECT_EQ(daemon_main_command({"--gda-daemon-stop"}), 2);
  std::string text;
  ASSERT_TRUE(fs_read_file(path, text, error));
  EXPECT_EQ(text, "{");
}

TEST_F(DaemonStop, RejectsAmbiguousProcessOrPort) {
  const auto path = daemon_info_path(home);
  std::string error;
  for (const auto* fields : {R"("port":1,"pid":1.5)", R"("port":65537,"pid":1)",
                             R"("port":1.5,"pid":1)", R"("port":1,"pid":4294967297)"}) {
    const auto text = std::string(R"({"token":"fixture","instance_id":"mock",)") + fields + "}";
    ASSERT_TRUE(fs_write_file(path, text, error));
    DaemonInfo parsed;
    EXPECT_FALSE(daemon_load_info(path, parsed)) << fields;
  }
}

}  // namespace
