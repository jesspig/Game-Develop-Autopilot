#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "app/native.hpp"
#include "model/exit_codes.hpp"
#include "platform/net.hpp"
#include "platform/platform.hpp"
#include "services/session/session.hpp"
#include "services/session/socket_channel.hpp"

namespace {

constexpr char kTestCredential[] = "token-1";

using namespace gda::cli::services::session;

std::string frame_of(const std::string& payload) { return encode_frame(payload); }

class ScriptChannel : public Channel {
 public:
  std::vector<std::string> script;
  std::vector<std::string> writes;
  bool closed = false;
  bool closed_by_peer = false;

  bool write_all(std::string_view bytes, std::string& error) override {
    error.clear();
    writes.push_back(std::string(bytes));
    return true;
  }

  bool read_some(std::string& out, int timeout_millis, bool& peer_closed, std::string& error) override {
    error.clear();
    peer_closed = false;
    (void)timeout_millis;
    if (closed_by_peer) {
      peer_closed = true;
      return false;
    }
    if (script.empty()) {
      out.clear();
      return true;
    }
    out = script.front();
    script.erase(script.begin());
    return true;
  }

  void close() override { closed = true; }
};

Endpoint tcp_endpoint() {
  Endpoint endpoint;
  endpoint.kind = EndpointKind::kTcp;
  endpoint.host = "127.0.0.1";
  endpoint.port = 6505;
  endpoint.token = kTestCredential;
  return endpoint;
}

SessionLimits fast_limits() {
  SessionLimits limits;
  limits.auth_timeout_millis = 30;
  limits.request_timeout_millis = 30;
  return limits;
}

constexpr char kAuthOk[] = R"({"v":1,"kind":"auth_response","id":"auth-1","status":"ok","error":0,"error_message":""})";
constexpr char kRequestFrame[] = R"({"v":1,"kind":"request","id":"req-1","method":"editor.status","params":[]})";

}  // namespace

TEST(SessionFrames, EncodesLengthPrefixedPayload) {
  const std::string frame = encode_frame("abc");
  ASSERT_EQ(frame.size(), 7u);
  EXPECT_EQ(static_cast<unsigned char>(frame[0]), 0u);
  EXPECT_EQ(static_cast<unsigned char>(frame[1]), 0u);
  EXPECT_EQ(static_cast<unsigned char>(frame[2]), 0u);
  EXPECT_EQ(static_cast<unsigned char>(frame[3]), 3u);
  EXPECT_EQ(frame.substr(4), "abc");
}

TEST(SessionFrames, BuildsTheAuthFrame) {
  std::string frame;
  ASSERT_TRUE(build_auth_frame("tok", "auth-1", frame));
  EXPECT_EQ(frame, R"({"v":1,"kind":"auth","id":"auth-1","params":{"gda_token":"tok"}})");
}

TEST(SessionAuth, AcceptsOkStatus) {
  ScriptChannel channel;
  channel.script.push_back(frame_of(kAuthOk));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  ASSERT_TRUE(session.authenticate(error)) << error.message;
  EXPECT_TRUE(session.authenticated());
  ASSERT_EQ(channel.writes.size(), 1u);
  EXPECT_TRUE(channel.writes[0].find(R"("kind":"auth")") != std::string::npos);
}

TEST(SessionAuth, ReportsFailureCodeAndMessage) {
  ScriptChannel channel;
  channel.script.push_back(frame_of(
      R"({"v":1,"kind":"auth_response","id":"auth-1","status":"error","error":7,"error_message":"bad token"})"));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  EXPECT_FALSE(session.authenticate(error));
  EXPECT_EQ(error.message, "native IPC authentication failed (code 7): bad token.");
  EXPECT_FALSE(error.request_sent);
  EXPECT_TRUE(error.retryable);
  EXPECT_FALSE(session.authenticated());
}

TEST(SessionAuth, TimesOut) {
  ScriptChannel channel;
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  EXPECT_FALSE(session.authenticate(error));
  EXPECT_EQ(error.message, "native IPC authentication timed out after 30 ms (tcp 127.0.0.1:6505).");
}

TEST(SessionAuth, RejectsOversizedPreAuthFrames) {
  ScriptChannel channel;
  std::string header;
  header.push_back('\0');
  header.push_back('\0');
  header.push_back('\x20');
  header.push_back('\x01');
  channel.script.push_back(header);
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  EXPECT_FALSE(session.authenticate(error));
  EXPECT_EQ(error.message, "the native IPC response exceeds the 8 KiB pre-auth frame limit.");
  EXPECT_TRUE(channel.closed);
}

TEST(SessionAuth, RejectsMalformedJsonFrames) {
  ScriptChannel channel;
  channel.script.push_back(frame_of("{not json"));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  EXPECT_FALSE(session.authenticate(error));
  EXPECT_EQ(error.message, "the native IPC server returned a frame that is not valid JSON.");
}

TEST(SessionRequest, MatchesByIdAndStripsResponsePrefix) {
  ScriptChannel channel;
  channel.script.push_back(frame_of(kAuthOk));
  channel.script.push_back(frame_of(R"({"v":1,"kind":"response","id":"unrelated","status":"ok"})"));
  const std::string expected = R"({"v":1,"kind":"response","id":"r-req-1","status":"ok"})";
  channel.script.push_back(frame_of(expected));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  ASSERT_TRUE(session.authenticate(error)) << error.message;
  std::string response;
  ASSERT_TRUE(session.request(kRequestFrame, "req-1", response, error)) << error.message;
  EXPECT_EQ(response, expected);
  EXPECT_EQ(channel.writes.size(), 2u);
  EXPECT_EQ(session.frames_received(), 3u);
}

TEST(SessionRequest, TimesOutWithoutResending) {
  ScriptChannel channel;
  channel.script.push_back(frame_of(kAuthOk));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  ASSERT_TRUE(session.authenticate(error)) << error.message;
  std::string response;
  EXPECT_FALSE(session.request(kRequestFrame, "req-1", response, error));
  EXPECT_EQ(error.message,
            "the native request timed out after 30 ms (tcp 127.0.0.1:6505); it was not retried.");
  EXPECT_TRUE(error.request_sent);
  EXPECT_EQ(channel.writes.size(), 2u);
}

TEST(SessionRequest, ReportsClosedConnectionAsSent) {
  ScriptChannel channel;
  channel.script.push_back(frame_of(kAuthOk));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  ASSERT_TRUE(session.authenticate(error)) << error.message;
  channel.closed_by_peer = true;
  std::string response;
  EXPECT_FALSE(session.request(kRequestFrame, "req-1", response, error));
  EXPECT_EQ(error.message,
            "native IPC connection closed (tcp 127.0.0.1:6505). The request req-1 had already been sent; "
            "the result is unknown and it was not retried.");
  EXPECT_TRUE(error.request_sent);
  EXPECT_EQ(channel.writes.size(), 2u);
}

TEST(SessionRequest, RefusesWhenTheSessionIsNotOpen) {
  ScriptChannel channel;
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  std::string response;
  EXPECT_FALSE(session.request(kRequestFrame, "req-1", response, error));
  EXPECT_EQ(error.message, "the native IPC session is not open.");
  EXPECT_TRUE(channel.writes.empty());
}

TEST(SessionSocket, AuthenticatesAndExchangesFramesOverLoopback) {
  std::uint16_t port = 0;
  gda::cli::platform::SocketHandle listener = gda::cli::platform::net_invalid_handle();
  const gda::cli::platform::NetStatus listen = gda::cli::platform::net_listen_loopback(port, listener);
  ASSERT_TRUE(gda::cli::platform::net_ok(listen)) << listen.message;

  Endpoint endpoint;
  endpoint.kind = EndpointKind::kTcp;
  endpoint.host = "127.0.0.1";
  endpoint.port = port;
  endpoint.token = kTestCredential;

  SocketChannel channel;
  std::string error_text;
  ASSERT_TRUE(channel.connect(endpoint, 2000, error_text)) << error_text;

  gda::cli::platform::SocketHandle peer = gda::cli::platform::net_invalid_handle();
  const gda::cli::platform::NetStatus accepted = gda::cli::platform::net_accept(listener, 2000, peer);
  ASSERT_TRUE(gda::cli::platform::net_ok(accepted)) << accepted.message;

  const std::string auth_response = frame_of(kAuthOk);
  const gda::cli::platform::NetStatus sent_auth =
      gda::cli::platform::net_send_all(peer, auth_response);
  ASSERT_TRUE(gda::cli::platform::net_ok(sent_auth)) << sent_auth.message;

  Session session(channel, endpoint, SessionLimits());
  SessionError error;
  ASSERT_TRUE(session.authenticate(error)) << error.message;

  const std::string response_frame = frame_of(R"({"v":1,"kind":"response","id":"r-req-1","status":"ok"})");
  const gda::cli::platform::NetStatus sent_response =
      gda::cli::platform::net_send_all(peer, response_frame);
  ASSERT_TRUE(gda::cli::platform::net_ok(sent_response)) << sent_response.message;

  std::string response;
  ASSERT_TRUE(session.request(kRequestFrame, "req-1", response, error)) << error.message;
  EXPECT_EQ(session.frames_received(), 2u);

  std::string received;
  char buffer[4096];
  for (int attempt = 0; attempt < 50; ++attempt) {
    std::size_t count = 0;
    const gda::cli::platform::NetStatus status =
        gda::cli::platform::net_recv(peer, buffer, sizeof(buffer), count);
    if (!gda::cli::platform::net_ok(status)) break;
    received.append(buffer, count);
    if (received.find(R"("kind":"request")") != std::string::npos) break;
  }
  EXPECT_TRUE(received.find(R"("kind":"auth")") != std::string::npos);
  EXPECT_TRUE(received.find(R"("method":"editor.status")") != std::string::npos);

  session.close();
  gda::cli::platform::net_close(peer);
  gda::cli::platform::net_close(listener);
}

TEST(SessionSocket, ReconnectClosesPreviousHandle) {
  std::uint16_t port = 0;
  gda::cli::platform::SocketHandle listener = gda::cli::platform::net_invalid_handle();
  ASSERT_TRUE(gda::cli::platform::net_ok(gda::cli::platform::net_listen_loopback(port, listener)));
  Endpoint endpoint;
  endpoint.kind = EndpointKind::kTcp;
  endpoint.host = "127.0.0.1";
  endpoint.port = port;
  endpoint.token = kTestCredential;
  SocketChannel channel;
  std::string error;
  ASSERT_TRUE(channel.connect(endpoint, 2000, error)) << error;
  gda::cli::platform::SocketHandle first = gda::cli::platform::net_invalid_handle();
  ASSERT_TRUE(gda::cli::platform::net_ok(gda::cli::platform::net_accept(listener, 2000, first)));
  ASSERT_TRUE(channel.connect(endpoint, 2000, error)) << error;
  gda::cli::platform::SocketHandle second = gda::cli::platform::net_invalid_handle();
  ASSERT_TRUE(gda::cli::platform::net_ok(gda::cli::platform::net_accept(listener, 2000, second)));
  bool readable = false;
  const gda::cli::platform::NetStatus wait =
      gda::cli::platform::net_wait_readable(first, 500, readable);
  char buffer[64];
  std::size_t received = 0;
  EXPECT_NE(wait.error, gda::cli::platform::NetError::kTimeout);
  const gda::cli::platform::NetStatus status =
      wait.error == gda::cli::platform::NetError::kPeerClosed || !readable
          ? wait
          : gda::cli::platform::net_recv(first, buffer, sizeof(buffer), received);
  EXPECT_EQ(status.error, gda::cli::platform::NetError::kPeerClosed);
  channel.close();
  gda::cli::platform::net_close(first);
  gda::cli::platform::net_close(second);
  gda::cli::platform::net_close(listener);
}

TEST(SessionSocket, CleanPeerCloseSetsClosedFlag) {
  std::uint16_t port = 0;
  gda::cli::platform::SocketHandle listener = gda::cli::platform::net_invalid_handle();
  ASSERT_TRUE(gda::cli::platform::net_ok(gda::cli::platform::net_listen_loopback(port, listener)));
  Endpoint endpoint;
  endpoint.kind = EndpointKind::kTcp;
  endpoint.host = "127.0.0.1";
  endpoint.port = port;
  endpoint.token = kTestCredential;
  SocketChannel channel;
  std::string error;
  ASSERT_TRUE(channel.connect(endpoint, 2000, error)) << error;
  gda::cli::platform::SocketHandle peer = gda::cli::platform::net_invalid_handle();
  ASSERT_TRUE(gda::cli::platform::net_ok(gda::cli::platform::net_accept(listener, 2000, peer)));
  gda::cli::platform::net_close(peer);
  std::string out;
  bool closed = false;
  EXPECT_FALSE(channel.read_some(out, 2000, closed, error));
  EXPECT_TRUE(closed);
  channel.close();
  gda::cli::platform::net_close(listener);
}

namespace {

std::string request_id_from(const std::string& frame) {
  const std::string key = "\"id\":\"";
  const std::size_t begin = frame.find(key);
  if (begin == std::string::npos) return std::string();
  const std::size_t start = begin + key.size();
  const std::size_t end = frame.find('"', start);
  if (end == std::string::npos) return std::string();
  return frame.substr(start, end - start);
}

class NativeResponseChannel : public Channel {
 public:
  std::string response_template;
  std::vector<std::string> script;
  int request_writes = 0;

  bool write_all(std::string_view bytes, std::string& error) override {
    error.clear();
    const std::string text(bytes);
    if (text.find("\"kind\":\"request\"") == std::string::npos) return true;
    ++request_writes;
    std::string response = response_template;
    const std::string id = request_id_from(text);
    const std::size_t placeholder = response.find("{id}");
    if (placeholder != std::string::npos) response.replace(placeholder, 4, id);
    script.push_back(encode_frame(response));
    return true;
  }

  bool read_some(std::string& out, int timeout_millis, bool& peer_closed, std::string& error) override {
    error.clear();
    peer_closed = false;
    (void)timeout_millis;
    if (script.empty()) {
      out.clear();
      return true;
    }
    out = script.front();
    script.erase(script.begin());
    return true;
  }

  void close() override {}
};

}  // namespace

TEST(NativeCall, MarksRequestSentWhenResultIsMalformed) {
  gda::cli::app::ChannelFactory factory = [](const Endpoint&, int, std::string&) -> std::unique_ptr<Channel> {
    std::unique_ptr<NativeResponseChannel> channel(new NativeResponseChannel());
    channel->script.push_back(frame_of(kAuthOk));
    channel->response_template =
        "{\"v\":1,\"kind\":\"response\",\"id\":\"r-{id}\",\"status\":\"ok\",\"params\":[]}";
    return channel;
  };
  const gda::cli::app::NativeCall call =
      gda::cli::app::native_call(tcp_endpoint(), "program.run",
          {{"program", R"({"steps":[{"verb":"get","backend":"godot","ref":{"dimension":"scene","value":"."}}]})"}}, "instance-1", 100, factory);
  EXPECT_FALSE(call.ok);
  EXPECT_TRUE(call.request_sent);
  EXPECT_NE(call.message.find("malformed"), std::string::npos);
}

namespace {

constexpr char kAuthBusy[] =
    R"({"v":1,"kind":"auth_response","id":"auth-1","status":"error","error":7,"error_message":"busy"})";
constexpr char kSuccessTemplate[] =
    R"({"v":1,"kind":"response","id":"r-{id}","status":"ok","params":[{"key":"result","value":"{}"}]})";
constexpr char kBackpressureTemplate[] =
    R"({"v":1,"kind":"response","id":"r-{id}","status":"error","error":15,"error_message":"too many in-flight IPC requests","params":[]})";

struct RetryState {
  int calls = 0;
  int connection_failures = 0;
  int auth_failures = 0;
  std::vector<int> sleeps;
};

gda::cli::app::ChannelFactory retry_factory(RetryState* state) {
  return [state](const Endpoint&, int, std::string& error) -> std::unique_ptr<Channel> {
    ++state->calls;
    if (state->connection_failures > 0) {
      --state->connection_failures;
      error = "connection refused";
      return nullptr;
    }
    std::unique_ptr<NativeResponseChannel> channel(new NativeResponseChannel());
    if (state->auth_failures > 0) {
      --state->auth_failures;
      channel->script.push_back(frame_of(kAuthBusy));
    } else {
      channel->script.push_back(frame_of(kAuthOk));
      channel->response_template = kSuccessTemplate;
    }
    return channel;
  };
}

gda::cli::services::session::SessionRetryPolicy deterministic_policy(RetryState* state) {
  gda::cli::services::session::SessionRetryPolicy policy;
  policy.max_attempts = 3;
  policy.backoff_millis = 10;
  policy.sleep_fn = [state](int millis) { state->sleeps.push_back(millis); };
  return policy;
}

gda::cli::app::NativeCall run_retry_call(RetryState* state, const gda::cli::services::session::SessionRetryPolicy& policy) {
  return gda::cli::app::native_call(tcp_endpoint(), "program.run",
      {{"program", R"({})"}}, "instance-1", 100, retry_factory(state), 30, "", "", policy);
}

}  // namespace

TEST(SessionRetryPolicy, OnlyRetriesWhenFailureIsRetryableAndNotSent) {
  SessionError error;
  error.failed = true;
  error.retryable = true;
  EXPECT_TRUE(should_retry_before_send(error));
  error.request_sent = true;
  EXPECT_FALSE(should_retry_before_send(error));
  error.request_sent = false;
  error.retryable = false;
  EXPECT_FALSE(should_retry_before_send(error));
}

TEST(NativeCallRetry, RetriesPreSendConnectionFailuresThenSucceeds) {
  RetryState state;
  state.connection_failures = 2;
  const gda::cli::services::session::SessionRetryPolicy policy = deterministic_policy(&state);
  const gda::cli::app::NativeCall call = run_retry_call(&state, policy);
  EXPECT_TRUE(call.ok) << call.message;
  EXPECT_EQ(state.calls, 3);
  ASSERT_EQ(state.sleeps.size(), 2u);
  EXPECT_EQ(state.sleeps[0], 10);
  EXPECT_EQ(state.sleeps[1], 20);
  EXPECT_TRUE(call.request_sent);
}

TEST(NativeCallRetry, GivesUpAfterBoundedPreSendRetries) {
  RetryState state;
  state.connection_failures = 3;
  const gda::cli::services::session::SessionRetryPolicy policy = deterministic_policy(&state);
  const gda::cli::app::NativeCall call = run_retry_call(&state, policy);
  EXPECT_FALSE(call.ok);
  EXPECT_EQ(state.calls, 3);
  ASSERT_EQ(state.sleeps.size(), 2u);
  EXPECT_EQ(state.sleeps[0], 10);
  EXPECT_EQ(state.sleeps[1], 20);
  EXPECT_FALSE(call.request_sent);
  EXPECT_EQ(call.exit_code, gda::cli::model::exit_value(gda::cli::model::ExitCode::kTransport));
  EXPECT_NE(call.message.find("connection failed"), std::string::npos);
}

TEST(NativeCallRetry, RetriesAuthFailuresBeforeSendingRequest) {
  RetryState state;
  state.auth_failures = 2;
  const gda::cli::services::session::SessionRetryPolicy policy = deterministic_policy(&state);
  const gda::cli::app::NativeCall call = run_retry_call(&state, policy);
  EXPECT_TRUE(call.ok) << call.message;
  EXPECT_EQ(state.calls, 3);
  ASSERT_EQ(state.sleeps.size(), 2u);
  EXPECT_TRUE(call.request_sent);
}

TEST(NativeCallRetry, DoesNotRetryAfterRequestWasSent) {
  RetryState state;
  gda::cli::app::ChannelFactory factory = [&state](const Endpoint&, int, std::string&) -> std::unique_ptr<Channel> {
    ++state.calls;
    std::unique_ptr<ScriptChannel> channel(new ScriptChannel());
    channel->script.push_back(frame_of(kAuthOk));
    return channel;
  };
  const gda::cli::services::session::SessionRetryPolicy policy = deterministic_policy(&state);
  const gda::cli::app::NativeCall call = gda::cli::app::native_call(
      tcp_endpoint(), "program.run", {{"program", R"({})"}}, "instance-1", 100,
      factory, 30, "", "", policy);
  EXPECT_FALSE(call.ok);
  EXPECT_EQ(state.calls, 1);
  EXPECT_TRUE(state.sleeps.empty());
  EXPECT_TRUE(call.request_sent);
  EXPECT_NE(call.message.find("timed out"), std::string::npos);
}

TEST(NativeCallRetry, ReportsInFlightBackpressureWithoutResending) {
  RetryState state;
  gda::cli::app::ChannelFactory factory = [&state](const Endpoint&, int, std::string&) -> std::unique_ptr<Channel> {
    ++state.calls;
    std::unique_ptr<NativeResponseChannel> channel(new NativeResponseChannel());
    channel->script.push_back(frame_of(kAuthOk));
    channel->response_template = kBackpressureTemplate;
    return channel;
  };
  const gda::cli::services::session::SessionRetryPolicy policy = deterministic_policy(&state);
  const gda::cli::app::NativeCall call = gda::cli::app::native_call(
      tcp_endpoint(), "program.run", {{"program", R"({})"}}, "instance-1", 100,
      factory, 30, "", "", policy);
  EXPECT_FALSE(call.ok);
  EXPECT_EQ(state.calls, 1);
  EXPECT_TRUE(state.sleeps.empty());
  EXPECT_TRUE(call.request_sent);
  EXPECT_EQ(call.exit_code, gda::cli::model::exit_value(gda::cli::model::ExitCode::kTransport));
  EXPECT_NE(call.message.find("in-flight"), std::string::npos);
}

TEST(NativeCallRetry, SurfacesMismatchedBackpressureFrameWithoutResending) {
  RetryState state;
  gda::cli::app::ChannelFactory factory = [&state](const Endpoint&, int, std::string&) -> std::unique_ptr<Channel> {
    ++state.calls;
    std::unique_ptr<ScriptChannel> channel(new ScriptChannel());
    channel->script.push_back(frame_of(kAuthOk));
    channel->script.push_back(frame_of(
        R"({"v":1,"kind":"response","id":"gcp-backpressure","status":"error","error":15,"error_message":"too many in-flight IPC requests","request_id":"unknown","params":[]})"));
    return channel;
  };
  const gda::cli::services::session::SessionRetryPolicy policy = deterministic_policy(&state);
  const gda::cli::app::NativeCall call = gda::cli::app::native_call(
      tcp_endpoint(), "program.run", {{"program", R"({})"}}, "instance-1", 100,
      factory, 30, "", "", policy);
  EXPECT_FALSE(call.ok);
  EXPECT_EQ(state.calls, 1);
  EXPECT_TRUE(state.sleeps.empty());
  EXPECT_TRUE(call.request_sent);
  EXPECT_EQ(call.exit_code, gda::cli::model::exit_value(gda::cli::model::ExitCode::kTransport));
  EXPECT_NE(call.message.find("in-flight"), std::string::npos);
}


TEST(SessionAuth, ReportsConfiguredFrameLimits) {
  ScriptChannel channel;
  std::string header;
  header.push_back('\0');
  header.push_back('\0');
  header.push_back('\x20');
  header.push_back('\x01');
  channel.script.push_back(header);
  SessionLimits limits = fast_limits();
  limits.max_pre_auth_frame_bytes = 1024;
  Session session(channel, tcp_endpoint(), limits);
  SessionError error;
  EXPECT_FALSE(session.authenticate(error));
  EXPECT_EQ(error.message, "the native IPC response exceeds the 1 KiB pre-auth frame limit.");
  EXPECT_TRUE(channel.closed);
}

TEST(SessionAuth, TimeoutClosesTheChannel) {
  ScriptChannel channel;
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  EXPECT_FALSE(session.authenticate(error));
  EXPECT_TRUE(channel.closed);
}

TEST(SessionEvents, ReportsMalformedJsonFrames) {
  ScriptChannel channel;
  channel.script.push_back(frame_of(kAuthOk));
  channel.script.push_back(frame_of("{not json"));
  Session session(channel, tcp_endpoint(), fast_limits());
  SessionError error;
  ASSERT_TRUE(session.authenticate(error)) << error.message;
  std::string frame;
  EXPECT_FALSE(session.read_event_frame(100, frame, error));
  EXPECT_TRUE(error.failed);
  EXPECT_NE(error.message.find("not valid JSON"), std::string::npos);
}

TEST(SessionSocket, TreatsTransientReceiveTimeoutAsEmptyChunk) {
  using namespace gda::cli::platform;
  const std::string self(__FILE__);
  const std::string root = path_parent(path_parent(path_parent(self)));
  const std::string path = path_join(path_join(root, "src"),
      path_join(path_join("cli", "services"),
          path_join("session", "socket_channel.cpp")));
  std::string source;
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_read_file(path, source, error)) << error;
  size_t at = 0;
  while ((at = source.find("\r\n", at)) != std::string::npos) {
    source.replace(at, 2, "\n");
    ++at;
  }
  EXPECT_NE(source.find("if (status.error == gda::cli::platform::NetError::kTimeout) return true;"),
            std::string::npos);
  EXPECT_NE(source.find("if (status.error == gda::cli::platform::NetError::kPeerClosed) {\n    closed = true;\n    close();"),
            std::string::npos);
}
