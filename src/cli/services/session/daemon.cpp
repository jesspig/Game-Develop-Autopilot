#include "services/session/daemon.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "model/envelope.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/lock.hpp"
#include "platform/net.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "platform/stdio.hpp"
#include "services/crypto/sha256.hpp"
#include "services/session/session.hpp"
#include "services/session/socket_channel.hpp"
#include "services/store/registry.hpp"
#include "services/target/plugin_index.hpp"
#include "services/target/target.hpp"

namespace gda {
namespace cli {
namespace services {
namespace session {
namespace {

constexpr std::int64_t kDaemonIdleExitMillis = 30000;
constexpr std::size_t kMaxDaemonFrameBytes = 16 * 1024 * 1024;

bool read_exact(platform::SocketHandle handle, char *buffer, std::size_t size,
                std::int64_t deadline_ms) {
  std::size_t done = 0;
  while (done < size) {
    const std::int64_t now = platform::clock_now_millis();
    if (now >= deadline_ms) {
      return false;
    }
    const int wait_ms =
        static_cast<int>(std::min<std::int64_t>(1000, deadline_ms - now));
    bool readable = false;
    const auto wait = platform::net_wait_readable(handle, wait_ms, readable);
    if (wait.error == platform::NetError::kTimeout) continue;
    if (!platform::net_ok(wait)) {
      return false;
    }
    if (!readable) {
      continue;
    }
    std::size_t received = 0;
    if (!platform::net_ok(platform::net_recv(handle, buffer + done, size - done, received))) {
      return false;
    }
    if (received == 0) {
      return false;
    }
    done += received;
  }
  return true;
}

bool read_line(platform::SocketHandle handle, std::string &line,
               std::int64_t deadline_ms) {
  line.clear();
  char c = 0;
  while (line.size() < 512) {
    if (!read_exact(handle, &c, 1, deadline_ms)) {
      return false;
    }
    if (c == '\n') {
      return true;
    }
    line.push_back(c);
  }
  return false;
}

bool write_text(platform::SocketHandle handle, std::string_view text) {
  return platform::net_ok(platform::net_send_all(handle, text));
}

bool parse_length_line(const std::string &line, char prefix, std::size_t &out) {
  if (line.size() < 3 || line[0] != prefix || line[1] != ' ') {
    return false;
  }
  std::size_t value = 0;
  for (std::size_t i = 2; i < line.size(); ++i) {
    const char c = line[i];
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10 + static_cast<std::size_t>(c - '0');
    if (value > kMaxDaemonFrameBytes) {
      return false;
    }
  }
  out = value;
  return true;
}

std::string make_daemon_token() {
  const std::string seed = std::to_string(platform::process_current_pid()) + ":" +
                           std::to_string(platform::clock_now_millis());
  return crypto::sha256_hex(seed).substr(0, 32);
}

std::string cli_home_for_daemon(const std::string &plugin_root) {
  std::string home;
  if (platform::env_get_non_empty("GDA_CLI_HOME", home)) {
    return platform::path_absolute(home);
  }
  return platform::path_join(plugin_root, "cli");
}

class DaemonInfoLock {
 public:
  explicit DaemonInfoLock(const std::string &path) : path_(path + ".lock") {
    acquired = platform::lock_acquire(path_, platform::kLockDefaultTimeoutMillis,
                                      platform::kLockDefaultStaleMillis).outcome == platform::LockOutcome::Acquired;
  }
  ~DaemonInfoLock() {
    if (acquired) platform::lock_release(path_);
  }
  DaemonInfoLock(const DaemonInfoLock &) = delete;
  DaemonInfoLock &operator=(const DaemonInfoLock &) = delete;
  bool acquired;

 private:
  std::string path_;
};

std::string daemon_info_text(const DaemonInfo &info) {
  model::JsonValue doc = model::JsonValue::object();
  doc.set("schema_version", model::JsonValue::number(1.0));
  doc.set("port", model::JsonValue::number(static_cast<double>(info.port)));
  doc.set("token", model::JsonValue::string(info.token));
  doc.set("pid", model::JsonValue::number(static_cast<double>(info.pid)));
  doc.set("instance_id", model::JsonValue::string(info.instance_id));
  return doc.dump_compact() + "\n";
}

bool read_frame_into(platform::SocketHandle handle, std::string &payload,
                     std::int64_t deadline_ms, bool &closed) {
  closed = false;
  std::string header;
  if (!read_line(handle, header, deadline_ms)) {
    closed = true;
    return false;
  }
  std::size_t len = 0;
  if (!parse_length_line(header, 'F', len)) {
    return false;
  }
  payload.assign(len, '\0');
  if (len > 0 && !read_exact(handle, payload.data(), len, deadline_ms)) {
    closed = true;
    return false;
  }
  return true;
}

void handle_daemon_client(platform::SocketHandle conn, Session &session,
                          const std::string &token, bool &running) {
  std::int64_t deadline = platform::clock_now_millis() + kDaemonIdleExitMillis;
  std::string presented;
  if (!read_line(conn, presented, deadline) || presented != token) {
    return;
  }
  if (!write_text(conn, "ok\n")) {
    return;
  }
  for (;;) {
    deadline = platform::clock_now_millis() + kDaemonIdleExitMillis;
    std::string header;
    if (!read_line(conn, header, deadline)) {
      return;
    }
    if (header == "Q") {
      write_text(conn, "ok\n");
      running = false;
      return;
    }
    std::size_t len = 0;
    if (!parse_length_line(header, 'F', len)) {
      return;
    }
    std::string frame(len, '\0');
    if (len > 0 && !read_exact(conn, frame.data(), len, deadline)) {
      return;
    }
    model::JsonValue doc;
    std::string parse_error;
    std::string request_id;
    if (model::parse_json(frame, doc, parse_error) && doc.is_object()) {
      const model::JsonValue *id = doc.find("id");
      if (id != nullptr && id->is_string()) {
        request_id = id->as_string();
      }
    }
    if (request_id.empty()) {
      write_text(conn, "E\n");
      return;
    }
    std::string response;
    SessionError error;
    if (!session.request(frame, request_id, response, error)) {
      write_text(conn, "E\n");
      running = false;
      return;
    }
    const std::string reply =
        "R " + std::to_string(response.size()) + "\n" + response;
    if (!write_text(conn, reply)) {
      return;
    }
  }
}

bool print_daemon_envelope(const std::string &command, const DaemonInfo &info,
                           bool running) {
  model::JsonValue data = model::JsonValue::object();
  data.set("running", model::JsonValue::boolean(running));
  data.set("port", model::JsonValue::number(static_cast<double>(info.port)));
  data.set("pid", model::JsonValue::number(static_cast<double>(info.pid)));
  data.set("instance_id", model::JsonValue::string(info.instance_id));
  const model::JsonValue payload =
      model::success_envelope(command, data, model::EnvelopeMeta(), model::JsonValue::array());
  std::string text = model::render_json(payload, false);
  text.push_back('\n');
  return platform::write_stdout(text);
}

int daemon_fail(const std::string &message) {
  platform::write_stderr("[gda] " + message + "\n");
  return 2;
}

std::string daemon_project_arg(const std::vector<std::string> &args) {
  for (std::size_t i = 1; i + 1 < args.size(); ++i) {
    if (args[i] == "--project") {
      return args[i + 1];
    }
  }
  std::string cwd;
  std::string error;
  if (platform::fs_current_directory(cwd, error)) {
    return cwd;
  }
  return std::string(".");
}

bool resolve_daemon_target(const std::string &project, target::ResolvedTarget &out) {
  const std::string plugin_root = target::plugin_index_root();
  const std::string cli_home = cli_home_for_daemon(plugin_root);
  target::TargetContext context;
  context.find_by_id = [cli_home](std::string_view id, target::InstanceEntry &entry) {
    store::RegistryEntry record;
    if (!store::registry_find_by_id(cli_home, id, record)) {
      return false;
    }
    entry.id = record.id;
    entry.project = record.project;
    entry.port = record.instance_port > 0 ? record.instance_port : record.port;
    entry.pid = record.pid;
    return true;
  };
  context.find_live_by_project = [cli_home](std::string_view path, target::InstanceEntry &entry) {
    store::RegistryEntry record;
    if (!store::registry_find_live_by_project(cli_home, path, record)) {
      return false;
    }
    entry.id = record.id;
    entry.project = record.project;
    entry.port = record.instance_port > 0 ? record.instance_port : record.port;
    entry.pid = record.pid;
    return true;
  };
  target::TargetSelector selector;
  selector.project = project;
  const target::TargetResult result =
      target::resolve_native_target(selector, context, project, plugin_root);
  if (!result.ok || !result.target.has_endpoint) {
    return false;
  }
  out = result.target;
  return true;
}

} // namespace

std::string daemon_default_info_path() {
  const std::string plugin_root = target::plugin_index_root();
  return daemon_info_path(cli_home_for_daemon(plugin_root));
}

std::string daemon_info_path(const std::string &cli_home) {
  return platform::path_join(cli_home, "daemon.json");
}

bool daemon_load_info(const std::string &path, DaemonInfo &out) {
  std::string text;
  std::string error;
  if (!platform::fs_read_file(path, text, error)) {
    return false;
  }
  model::JsonValue doc;
  if (!model::parse_json(text, doc, error) || !doc.is_object()) {
    return false;
  }
  const model::JsonValue *port = doc.find("port");
  const model::JsonValue *token = doc.find("token");
  const model::JsonValue *pid = doc.find("pid");
  const model::JsonValue *instance_id = doc.find("instance_id");
  if (port == nullptr || !port->is_number() || token == nullptr || !token->is_string() ||
      pid == nullptr || !pid->is_number() || instance_id == nullptr ||
      !instance_id->is_string()) {
    return false;
  }
  const double port_number = port->as_number();
  const double process_id = pid->as_number();
#ifdef _WIN32
  constexpr double max_pid = UINT32_MAX;
#else
  constexpr double max_pid = INT32_MAX;
#endif
  if (!(port_number >= 1 && port_number <= UINT16_MAX && std::trunc(port_number) == port_number &&
        process_id >= 1 && process_id <= max_pid && std::trunc(process_id) == process_id) ||
      token->as_string().empty() || token->as_string().find_first_of("\r\n") != std::string::npos) {
    return false;
  }
  out.port = static_cast<std::uint16_t>(port_number);
  out.token = token->as_string();
  out.pid = static_cast<std::int64_t>(process_id);
  out.instance_id = instance_id->as_string();
  return true;
}

bool daemon_store_info(const std::string &path, const DaemonInfo &info) {
  const DaemonInfoLock lock(path);
  if (!lock.acquired) return false;
  std::string error;
  const auto temp = path + "." + std::to_string(platform::process_current_pid()) + ".tmp";
  if (!platform::fs_write_file(temp, daemon_info_text(info), error)) return false;
  if (platform::fs_replace_file(temp, path, error)) return true;
  platform::fs_remove_file(temp, error);
  return false;
}

bool daemon_clear_info(const std::string &path, const DaemonInfo &expected) {
  const DaemonInfoLock lock(path);
  if (!lock.acquired) return false;
  DaemonInfo current;
  if (!daemon_load_info(path, current)) return !platform::fs_exists(path);
  if (current.pid != expected.pid || current.port != expected.port ||
      current.token != expected.token || current.instance_id != expected.instance_id) {
    return true;
  }
  std::string error;
  return platform::fs_remove_file(path, error);
}

bool daemon_is_alive(const DaemonInfo &info) {
  return info.pid > 0 && platform::process_is_alive(info.pid);
}

DaemonConnection::~DaemonConnection() { close(); }

bool DaemonConnection::open(const DaemonInfo &info, std::string &error) {
  close();
  platform::net_startup();
  handle_ = platform::net_invalid_handle();
  if (!platform::net_ok(platform::net_connect_tcp("127.0.0.1", info.port, 5000, handle_))) {
    error = "daemon connect failed";
    return false;
  }
  const std::int64_t deadline = platform::clock_now_millis() + 5000;
  bool ok = write_text(handle_, info.token + "\n");
  std::string greeting;
  if (ok) {
    ok = read_line(handle_, greeting, deadline) && greeting == "ok";
  }
  if (!ok) {
    error = "daemon handshake failed";
    close();
    return false;
  }
  connected_ = true;
  return true;
}

DaemonDelivery DaemonConnection::request(const std::string &frame, int timeout_millis,
                               std::string &response, std::string &error) {
  if (!connected_) {
    error = "daemon not connected";
    return DaemonDelivery::NotSent;
  }
  const std::int64_t deadline =
      platform::clock_now_millis() + (timeout_millis > 0 ? timeout_millis : 30000);
  bool ok = write_text(handle_, "F " + std::to_string(frame.size()) + "\n" + frame);
  std::string header;
  if (ok) {
    ok = read_line(handle_, header, deadline);
  }
  std::size_t len = 0;
  if (ok && parse_length_line(header, 'R', len)) {
    response.assign(len, '\0');
    ok = len == 0 || read_exact(handle_, response.data(), len, deadline);
  } else {
    ok = false;
  }
  if (!ok) {
    error = "daemon request failed after send attempt; the result is unknown and it was not retried.";
    close();
    return DaemonDelivery::Unknown;
  }
  return DaemonDelivery::Replied;
}

void DaemonConnection::close() {
  if (handle_.value != platform::net_invalid_handle().value) {
    platform::net_close(handle_);
    connected_ = false;
  }
  handle_ = platform::net_invalid_handle();
}

DaemonDelivery daemon_try_request(const DaemonInfo &info, const std::string &frame,
                        int timeout_millis, std::string &response,
                        std::string &error) {
  DaemonConnection connection;
  if (!connection.open(info, error)) {
    return DaemonDelivery::NotSent;
  }
  return connection.request(frame, timeout_millis, response, error);
}

bool daemon_request_shutdown(const DaemonInfo &info) {
  platform::net_startup();
  platform::SocketHandle handle = platform::net_invalid_handle();
  bool ok = platform::net_ok(platform::net_connect_tcp("127.0.0.1", info.port, 3000, handle));
  if (ok) {
    ok = write_text(handle, info.token + "\n");
  }
  std::string greeting;
  const std::int64_t deadline = platform::clock_now_millis() + 3000;
  if (ok) {
    ok = read_line(handle, greeting, deadline) && greeting == "ok";
  }
  if (ok) {
    ok = write_text(handle, "Q\n");
  }
  std::string reply;
  if (ok) {
    ok = read_line(handle, reply, deadline) && reply == "ok";
  }
  platform::net_close(handle);
  platform::net_shutdown();
  return ok;
}

int daemon_run_for_target(const target::ResolvedTarget &target,
                          const std::string &info_path) {
  platform::net_startup();
  SocketChannel channel;
  std::string error;
  if (!channel.connect(target.endpoint, 5000, error)) {
    platform::write_stdout("[gda-daemon] plugin connect failed: " + error + "\n");
    platform::net_shutdown();
    return 2;
  }
  SessionLimits limits;
  limits.auth_timeout_millis = 1000;
  limits.request_timeout_millis = 30000;
  Session session(channel, target.endpoint, limits);
  SessionError session_error;
  if (!session.authenticate(session_error)) {
    platform::write_stdout("[gda-daemon] plugin auth failed: " + session_error.message + "\n");
    platform::net_shutdown();
    return 2;
  }
  std::uint16_t port = 0;
  platform::SocketHandle listener = platform::net_invalid_handle();
  if (!platform::net_ok(platform::net_listen_loopback(port, listener))) {
    platform::write_stdout("[gda-daemon] listen failed\n");
    platform::net_shutdown();
    return 2;
  }
  DaemonInfo info;
  info.port = port;
  info.token = make_daemon_token();
  info.pid = platform::process_current_pid();
  info.instance_id = target.instance_id;
  if (!daemon_store_info(info_path, info)) {
    platform::net_close(listener);
    platform::net_shutdown();
    return 2;
  }
  platform::write_stdout("[gda-daemon] listening port=" + std::to_string(port) +
                        " pid=" + std::to_string(info.pid) + "\n");
  bool running = true;
  std::int64_t last_activity = platform::clock_now_millis();
  while (running) {
    platform::SocketHandle conn = platform::net_invalid_handle();
    const platform::NetStatus accepted = platform::net_accept(listener, 1000, conn);
    if (!platform::net_ok(accepted)) {
      if (platform::clock_now_millis() - last_activity > kDaemonIdleExitMillis) {
        break;
      }
      continue;
    }
    handle_daemon_client(conn, session, info.token, running);
    platform::net_close(conn);
    last_activity = platform::clock_now_millis();
  }
  const bool cleared = daemon_clear_info(info_path, info);
  session.close();
  platform::net_close(listener);
  platform::net_shutdown();
  return cleared ? 0 : daemon_fail("could not clear daemon record");
}

int daemon_main_command(const std::vector<std::string> &args) {
  const std::string &mode = args[0];
  const std::string plugin_root = target::plugin_index_root();
  const std::string cli_home = cli_home_for_daemon(plugin_root);
  const std::string info_path = daemon_info_path(cli_home);
  if (mode == "--gda-daemon-run") {
    const std::string project = args.size() > 1 ? args[1] : daemon_project_arg(args);
    target::ResolvedTarget resolved;
    if (!resolve_daemon_target(project, resolved)) {
      platform::write_stdout("[gda-daemon] target resolve failed\n");
      return 2;
    }
    return daemon_run_for_target(resolved, info_path);
  }
  if (mode == "--gda-daemon-status") {
    DaemonInfo info;
    const bool loaded = daemon_load_info(info_path, info);
    print_daemon_envelope("daemon.status", info, loaded && daemon_is_alive(info));
    return 0;
  }
  if (mode == "--gda-daemon-stop") {
    DaemonInfo info;
    if (!daemon_load_info(info_path, info)) {
      if (platform::fs_exists(info_path)) return daemon_fail("invalid or unreadable daemon record");
      print_daemon_envelope("daemon.stop", info, false);
      return 0;
    }
    const bool was_alive = daemon_is_alive(info);
    if (was_alive) {
      if (!daemon_request_shutdown(info)) {
        return daemon_fail("daemon shutdown was not acknowledged; refusing to terminate by PID");
      }
      for (int i = 0; i < 30 && daemon_is_alive(info); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      if (daemon_is_alive(info)) {
        return daemon_fail("daemon acknowledged shutdown but did not exit before the timeout");
      }
    }
    if (!daemon_clear_info(info_path, info)) return daemon_fail("could not clear daemon record");
    print_daemon_envelope("daemon.stop", info, false);
    return 0;
  }
  if (mode == "--gda-daemon-start") {
    std::string project = daemon_project_arg(args);
    std::string error;
    if (platform::fs_exists(project)) {
      project = platform::path_absolute(project);
    }
    DaemonInfo existing;
    if (daemon_load_info(info_path, existing) && daemon_is_alive(existing)) {
      target::ResolvedTarget resolved;
      if (resolve_daemon_target(project, resolved) &&
          resolved.instance_id == existing.instance_id) {
        print_daemon_envelope("daemon.start", existing, true);
        return 0;
      }
    }
    target::ResolvedTarget resolved;
    if (!resolve_daemon_target(project, resolved)) {
      return daemon_fail("no running plugin instance for daemon start");
    }
    std::string executable;
    if (!platform::process_executable_path(executable)) {
      return daemon_fail("cannot locate daemon executable");
    }
    platform::ProcessLaunch launch;
    launch.executable = executable;
    launch.arguments = {"--gda-daemon-run", project};
    launch.working_directory = project;
    if (!platform::fs_make_directories(cli_home, error)) {
      return daemon_fail("daemon home unavailable: " + cli_home + " (" + error + ")");
    }
    launch.log_path =
        platform::path_absolute(platform::path_join(cli_home, "daemon.log"));
    const platform::ProcessStart started = platform::process_launch(launch);
    if (!started.started) {
      return daemon_fail("daemon launch failed: " + started.error);
    }
    for (int i = 0; i < 50; ++i) {
      DaemonInfo info;
      if (daemon_load_info(info_path, info) && daemon_is_alive(info)) {
        print_daemon_envelope("daemon.start", info, true);
        return 0;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return daemon_fail("daemon did not become ready");
  }
  return daemon_fail("unknown daemon mode: " + mode);
}

}
}
}
}
