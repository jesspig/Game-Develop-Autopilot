#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "platform/net.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/session/session.hpp"
#include "services/target/plugin_index.hpp"
#include "services/target/probe.hpp"
#include "services/target/target.hpp"
#include "app/commands/universal_discovery.hpp"
#include "services/target/instance_registry.hpp"

namespace {

using namespace gda::cli::services::target;

std::string temp_root() {
  std::string configured;
  if (gda::cli::platform::env_get_non_empty("GDA_TEST_TMPDIR", configured)) {
    return gda::cli::platform::path_absolute(configured);
  }
  std::string current;
  std::string error;
  if (!gda::cli::platform::fs_current_directory(current, error)) return std::string(".");
  return gda::cli::platform::path_absolute(gda::cli::platform::path_join(current, "gda_test_tmp"));
}

class TargetTest : public ::testing::Test {
 protected:
  void SetUp() override {
    root_ = gda::cli::platform::path_join(temp_root(), "gda-target-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" + std::to_string(gda::cli::platform::clock_now_millis()));
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(root_, error)) << error;
    project_ = gda::cli::platform::path_join(root_, "project");
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(project_, error)) << error;
    clear_endpoint_alive_cache();
  }

  void TearDown() override {
    std::string error;
    gda::cli::platform::fs_remove_tree(root_, error);
    clear_endpoint_alive_cache();
  }

  void write_record(const std::string& name, const std::string& body) const {
    const std::string directory = gda::cli::platform::path_join(
        gda::cli::platform::path_join(gda::cli::platform::path_join(root_, "projects"), "demo"), "instances");
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(directory, error)) << error;
    ASSERT_TRUE(gda::cli::platform::fs_write_file(gda::cli::platform::path_join(directory, name), body, error)) << error;
  }

  std::string json_path(const std::string& path) const {
    std::string escaped;
    for (const char ch : path) {
      if (ch == '\\' || ch == '"') escaped.push_back('\\');
      escaped.push_back(ch);
    }
    return escaped;
  }

  std::string root_;
  std::string project_;
};

class ScriptChannel : public gda::cli::services::session::Channel {
 public:
  std::vector<std::string> script;
  std::size_t writes = 0;

  bool write_all(std::string_view, std::string& error) override {
    error.clear();
    ++writes;
    return true;
  }

  bool read_some(std::string& out, int, bool& closed, std::string& error) override {
    error.clear();
    closed = false;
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

TEST_F(TargetTest, PluginIndexReadsRecordsAndFindsThemByProject) {
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(gda::cli::platform::process_current_pid()) +
                            R"(","pid":)" + std::to_string(gda::cli::platform::process_current_pid()) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":1,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  std::vector<PluginInstanceRecord> records;
  ASSERT_TRUE(read_plugin_instance_index(root_, records));
  ASSERT_EQ(records.size(), 1u);
  EXPECT_TRUE(records[0].ipc.present);
  EXPECT_EQ(records[0].native_port(), 7001);
  EXPECT_EQ(records[0].ipc.endpoint.token, "tok");
  const PluginInstanceRecord* found = find_plugin_record_by_project(records, project_);
  ASSERT_NE(found, nullptr);
  EXPECT_EQ(found->native_port(), 7001);
}

TEST_F(TargetTest, PluginIndexParsesBackendFieldWithGodotDefault) {
  const std::string pid = std::to_string(gda::cli::platform::process_current_pid());
  write_record("unity.json", std::string(R"({"backend":"unity","instance_id":"u1","pid":)") + pid +
                             R"(,"project_path":")" + json_path(project_) +
                             R"(","started_at":1,"version":"0.4.4-dev","port":7003,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7003,"token":"tok"}}})");
  write_record("godot.json", std::string(R"({"instance_id":"g1","pid":)") + pid +
                             R"(,"project_path":")" + json_path(project_) +
                             R"(","started_at":1,"version":"0.4.4-dev","port":7004,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7004,"token":"tok"}}})");
  std::vector<PluginInstanceRecord> records;
  ASSERT_TRUE(read_plugin_instance_index(root_, records));
  ASSERT_EQ(records.size(), 2u);
  ASSERT_NE(records[0].instance_id, records[1].instance_id);
  EXPECT_EQ(records[0].backend, records[0].instance_id == "u1" ? "unity" : "godot");
  EXPECT_EQ(records[1].backend, records[1].instance_id == "u1" ? "unity" : "godot");
}

TEST_F(TargetTest, ResolvesPluginIndexByProject) {
  write_record("a.json", std::string(R"({"instance_id":"p1","pid":)") + std::to_string(gda::cli::platform::process_current_pid()) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  TargetSelector selector;
  selector.project = project_;
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_TRUE(result.ok) << result.failure.message;
  EXPECT_EQ(result.target.chain, "plugin-index");
  EXPECT_EQ(result.target.source, "project");
  EXPECT_EQ(result.target.port, 7001);
  EXPECT_TRUE(result.target.has_endpoint);
  EXPECT_EQ(result.target.endpoint.port, 7001);
  EXPECT_EQ(result.target.instance_id, "p1");
}


TEST_F(TargetTest, NonLoopbackHostRecordHasNoNativeEndpoint) {
  const std::string body = std::string(R"({"instance_id":"p1","pid":)") + std::to_string(gda::cli::platform::process_current_pid()) +
                             R"(,"project_path":")" + json_path(project_) +
                             R"(","started_at":2,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"203.0.113.1","port":7001,"token":"tok"}}})";
  write_record("a.json", body);
  std::vector<PluginInstanceRecord> records;
  ASSERT_TRUE(read_plugin_instance_index(root_, records));
  ASSERT_EQ(records.size(), 1u);
  EXPECT_FALSE(records[0].ipc.present);
}


TEST_F(TargetTest, AliveOlderPreferredOverDeadNewerInPluginIndex) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  write_record("old.json", std::string(R"({"instance_id":"p-old","pid":)") + std::to_string(pid) +
                             R"(,"project_path":")" + json_path(project_) +
                             R"(","started_at":1,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  write_record("new.json", std::string(R"({"instance_id":"p-new","pid":999999,)") +
                             R"("project_path":")" + json_path(project_) +
                             R"(","started_at":99,"version":"0.4.3","port":7002,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7002,"token":"tok"}}})");
  std::vector<PluginInstanceRecord> records;
  ASSERT_TRUE(read_plugin_instance_index(root_, records));
  ASSERT_EQ(records.size(), 2u);
  const PluginInstanceRecord* found = find_plugin_record_by_project(records, project_);
  ASSERT_NE(found, nullptr);
  EXPECT_EQ(found->instance_id, "p-old");
}
TEST_F(TargetTest, ResolvesByIdFromThePluginIndex) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  const std::string socket_path =
      gda::cli::platform::path_join(root_, "gda-7f3a-" + std::to_string(pid) + "-abcdef12.sock");
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(pid) + R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","endpoints":{"ipc":{"kind":"unix","path":")" +
                            json_path(socket_path) + R"(","token":"tok"}}})");
  TargetSelector selector;
  selector.id = "p" + std::to_string(pid);
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_TRUE(result.ok) << result.failure.message;
  EXPECT_EQ(result.target.chain, "id");
  EXPECT_TRUE(result.target.has_endpoint);
  EXPECT_EQ(result.target.endpoint.path, socket_path);
}


TEST_F(TargetTest, ResolvesSocketFromThePluginIndex) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  const std::string socket_path =
      gda::cli::platform::path_join(root_, "gda-7f3a-" + std::to_string(pid) + "-abcdef12.sock");
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(pid) + R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","endpoints":{"ipc":{"kind":"unix","path":")" +
                            json_path(socket_path) + R"(","token":"tok"}}})");
  TargetSelector selector;
  selector.socket_text = socket_path;
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_TRUE(result.ok) << result.failure.message;
  EXPECT_EQ(result.target.chain, "socket");
  EXPECT_TRUE(result.target.has_endpoint);
  EXPECT_EQ(result.target.endpoint.path, socket_path);
}

TEST_F(TargetTest, ResolvesTcpSocketFromThePluginIndex) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(pid) +
                            R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  for (const char* text : {"127.0.0.1:7001", "tcp 127.0.0.1:7001"}) {
    TargetSelector selector;
    selector.socket_text = text;
    const TargetResult result = resolve_native_target(selector, project_, root_);
    ASSERT_TRUE(result.ok) << result.failure.message;
    EXPECT_EQ(result.target.chain, "socket");
    EXPECT_TRUE(result.target.has_endpoint);
    EXPECT_EQ(result.target.endpoint.kind, gda::cli::services::session::EndpointKind::kTcp);
    EXPECT_EQ(result.target.endpoint.port, 7001);
  }
}

TEST_F(TargetTest, ResolvesTcpByIdFromThePluginIndex) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(pid) +
                            R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  TargetSelector selector;
  selector.id = "p" + std::to_string(pid);
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_TRUE(result.ok) << result.failure.message;
  EXPECT_EQ(result.target.chain, "id");
  EXPECT_TRUE(result.target.has_endpoint);
  EXPECT_EQ(result.target.endpoint.kind, gda::cli::services::session::EndpointKind::kTcp);
  EXPECT_EQ(result.target.endpoint.port, 7001);
  EXPECT_EQ(result.target.instance_id, "p" + std::to_string(pid));
}

TEST_F(TargetTest, RejectsTcpSocketSelectorWithoutMatchingRecord) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(pid) +
                            R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  TargetSelector selector;
  selector.socket_text = "127.0.0.1:7999";
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_FALSE(result.ok);
  EXPECT_EQ(result.failure.exit_code, 2);
  EXPECT_EQ(result.failure.source, "socket");
  EXPECT_EQ(result.failure.chain, "socket");
  EXPECT_NE(result.failure.message.find("127.0.0.1:7999"), std::string::npos);
}

TEST_F(TargetTest, RejectsUnixSocketRecordWhosePathPidDisagreesWithRecordPid) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  const std::string socket_path =
      gda::cli::platform::path_join(root_, "gda-7f3a-" + std::to_string(pid + 1) + "-abcdef12.sock");
  write_record("a.json", std::string(R"({"instance_id":"p)") + std::to_string(pid) + R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","endpoints":{"ipc":{"kind":"unix","path":")" +
                            json_path(socket_path) + R"(","token":"tok"}}})");
  TargetSelector selector;
  selector.id = "p" + std::to_string(pid);
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_FALSE(result.ok);
  EXPECT_EQ(result.failure.exit_code, 2);
  EXPECT_EQ(result.failure.source, "id");
}

TEST_F(TargetTest, ReportsMissingInstanceWithChainAndSource) {
  TargetSelector selector;
  selector.project = project_;
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_FALSE(result.ok);
  EXPECT_EQ(result.failure.exit_code, 2);
  EXPECT_EQ(result.failure.message, "no running Game Develop Autopilot instance for " + project_);
  EXPECT_EQ(result.failure.chain, "plugin-index");
  EXPECT_EQ(result.failure.source, "project");
}

TEST_F(TargetTest, RejectsMultipleSelectors) {
  TargetSelector selector;
  selector.id = "a";
  selector.project = "b";
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_FALSE(result.ok);
  EXPECT_EQ(result.failure.exit_code, 3);
  EXPECT_EQ(result.failure.message, "use only one of --id/--socket/--port/--project");
}

TEST_F(TargetTest, RejectsLegacyTransportEnvironment) {
  std::string original;
  const bool had = gda::cli::platform::env_get("GDA_PORT", original);
  ASSERT_TRUE(gda::cli::platform::env_set("GDA_PORT", "6505"));
  TargetSelector selector;
  selector.project = project_;
  const TargetResult result = resolve_native_target(selector, project_, root_);
  if (had) {
    gda::cli::platform::env_set("GDA_PORT", original);
  } else {
    gda::cli::platform::env_set("GDA_PORT", "");
  }
  ASSERT_FALSE(result.ok);
  EXPECT_EQ(result.failure.exit_code, 3);
  EXPECT_EQ(result.failure.detail_code, "transport_env_refused");
  ASSERT_EQ(result.failure.variables.size(), 1u);
  EXPECT_EQ(result.failure.variables[0], "GDA_PORT");
}

TEST_F(TargetTest, ReportsUnknownInstance) {
  TargetSelector selector;
  selector.id = "missing-id";
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_FALSE(result.ok);
  EXPECT_EQ(result.failure.message,
            "unknown instance: missing-id (run 'gda discover --instances' to inspect loopback registrations)");
}


TEST_F(TargetTest, RejectsAmbiguousProject) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  for (const char* name : {"a.json", "b.json"}) {
    write_record(name, std::string(R"({"instance_id":")") + name + R"(","pid":)" + std::to_string(pid) +
                            R"(,"project_path":")" + json_path(project_) +
                            R"(","started_at":2,"version":"0.4.3","port":7001,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7001,"token":"tok"}}})");
  }
  TargetSelector selector;
  selector.project = project_;
  const TargetResult result = resolve_native_target(selector, project_, root_);
  ASSERT_FALSE(result.ok);
  EXPECT_TRUE(result.failure.ambiguous);
  EXPECT_EQ(result.failure.candidates.size(), 2u);
  EXPECT_EQ(result.failure.message, "project " + project_ + " has 2 live instances; select one with --id");
}

TEST(ProbeIdentity, ParsesSocketPathNames) {
  SocketPathIdentity identity;
  ASSERT_TRUE(parse_socket_path_identity("C:\\tmp\\gda-7f3a-1234-abcdef12.sock", identity));
  EXPECT_EQ(identity.pid, 1234);
  EXPECT_EQ(identity.suffix, "abcdef12");
  EXPECT_FALSE(parse_socket_path_identity("/tmp/plain.sock", identity));
  EXPECT_FALSE(parse_socket_path_identity("/tmp/gda-7f3a-0-abcdef12.sock", identity));
  EXPECT_FALSE(parse_socket_path_identity("/tmp/gda-7f3a-1234-xyz.sock", identity));
}

TEST(ProbeLevels, ParsesOnlyLightAndStrict) {
  ProbeLevel level = ProbeLevel::kStrict;
  EXPECT_TRUE(parse_probe_level("", level));
  EXPECT_EQ(level, ProbeLevel::kLight);
  EXPECT_TRUE(parse_probe_level("strict", level));
  EXPECT_EQ(level, ProbeLevel::kStrict);
  EXPECT_FALSE(parse_probe_level("deep", level));
}

TEST(ProbeEndpoints, LightAcceptsAndStrictRejectsASilentListener) {
  std::uint16_t port = 0;
  gda::cli::platform::SocketHandle listener = gda::cli::platform::net_invalid_handle();
  const gda::cli::platform::NetStatus listen = gda::cli::platform::net_listen_loopback(port, listener);
  ASSERT_TRUE(gda::cli::platform::net_ok(listen)) << listen.message;

  gda::cli::services::session::Endpoint endpoint;
  endpoint.kind = gda::cli::services::session::EndpointKind::kTcp;
  endpoint.host = "127.0.0.1";
  endpoint.port = port;

  EXPECT_TRUE(probe_endpoint(endpoint, ProbeLevel::kLight, 500));
  EXPECT_FALSE(probe_endpoint(endpoint, ProbeLevel::kStrict, 100));
  gda::cli::platform::net_close(listener);
}

TEST(ProbeEndpoints, StrictAcceptsAnAuthenticatingPeer) {
  gda::cli::services::session::Endpoint endpoint;
  endpoint.kind = gda::cli::services::session::EndpointKind::kTcp;
  endpoint.host = "127.0.0.1";
  endpoint.port = 6505;
  bool channel_created = false;
  const ChannelFactory factory = [&channel_created](const gda::cli::services::session::Endpoint&, int,
                                                    std::string&) -> std::unique_ptr<gda::cli::services::session::Channel> {
    channel_created = true;
    std::unique_ptr<ScriptChannel> channel(new ScriptChannel());
    channel->script.push_back(gda::cli::services::session::encode_frame(
        R"({"v":1,"kind":"auth_response","id":"auth-1","status":"ok","error":0,"error_message":""})"));
    return std::unique_ptr<gda::cli::services::session::Channel>(channel.release());
  };
  EXPECT_TRUE(probe_endpoint(endpoint, ProbeLevel::kStrict, 100, factory));
  EXPECT_TRUE(channel_created);
}

TEST(ProbeEndpoints, EndpointAliveUsesATtlCache) {
  clear_endpoint_alive_cache();
  EXPECT_FALSE(cached_endpoint_alive(6505));
  prime_endpoint_alive(6505, true);
  EXPECT_TRUE(cached_endpoint_alive(6505));
  clear_endpoint_alive_cache();
  EXPECT_FALSE(cached_endpoint_alive(6505));
}
TEST(ProbeEndpoints, EndpointAliveCacheIsKeyedByHost) {
  clear_endpoint_alive_cache();
  prime_endpoint_alive("::1", 6505, true);
  EXPECT_TRUE(cached_endpoint_alive("::1", 6505));
  EXPECT_FALSE(cached_endpoint_alive(6505));
  EXPECT_TRUE(endpoint_alive("::1", 6505));
  clear_endpoint_alive_cache();
}
TEST_F(TargetTest, ResolvesExplicitProjectFromThatProjectsOwnInstanceIndex) {
  const std::int64_t pid = gda::cli::platform::process_current_pid();
  const std::string target_project = gda::cli::platform::path_join(root_, "target-project");
  const std::string target_index = gda::cli::platform::path_join(target_project, ".gda");
  const std::string instances = gda::cli::platform::path_join(target_index, "instances");
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(instances, error)) << error;
  const std::string body = std::string(R"({"instance_id":"target-1","pid":)") + std::to_string(pid) +
                           R"(,"project_path":")" + json_path(target_project) +
                           R"(","started_at":1,"version":"0.4.3","port":7301,"endpoints":{"ipc":{"kind":"tcp","host":"127.0.0.1","port":7301,"token":"tok"}}})";
  ASSERT_TRUE(gda::cli::platform::fs_write_file(
      gda::cli::platform::path_join(instances, "a.json"), body, error)) << error;
  const std::string own_index = gda::cli::platform::path_join(root_, "own-index");
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(own_index, error)) << error;
  TargetSelector selector;
  selector.project = target_project;
  const TargetResult result = resolve_native_target(selector, project_, own_index);
  ASSERT_TRUE(result.ok) << result.failure.message;
  EXPECT_EQ(result.target.instance_id, "target-1");
  EXPECT_EQ(result.target.port, 7301);
  EXPECT_TRUE(result.target.has_endpoint);
  EXPECT_EQ(result.target.endpoint.port, 7301);
  EXPECT_EQ(result.target.chain, "plugin-index");
}

TEST_F(TargetTest, UniversalRegistryRejectsNonLoopbackAndMarksStale) {
  using namespace gda::cli::services::target;
  const std::string path = gda::cli::platform::path_join(root_, "instances.jsonl");
  std::string error;
  InstanceRegistration remote;
  remote.instance_id = "remote-1";
  remote.backend = "krita";
  remote.host = "192.168.1.10";
  remote.port = 9000;
  remote.updated_at = "2026-12-31T08:00:00Z";
  EXPECT_FALSE(register_instance(path, remote, error));
  InstanceRegistration local;
  local.instance_id = "local-1";
  local.backend = "godot";
  local.host = "127.0.0.1";
  local.port = 7301;
  local.project = "C:/Users/secret/project";
  local.updated_at = "2026-12-31T08:00:00Z";
  ASSERT_TRUE(register_instance(path, local, error)) << error;
  EXPECT_TRUE(mark_instance_stale(path, "local-1", error)) << error;
  std::vector<InstanceRegistration> loaded;
  ASSERT_TRUE(load_registrations(path, loaded, error)) << error;
  ASSERT_EQ(loaded.size(), 1U);
  EXPECT_TRUE(loaded.front().stale);
  std::size_t removed = 0;
  ASSERT_TRUE(prune_stale_registrations(path, [](const InstanceRegistration&) { return true; },
                                        removed, error))
      << error;
  EXPECT_EQ(removed, 0U);
  ASSERT_TRUE(prune_stale_registrations(path, [](const InstanceRegistration&) { return false; },
                                        removed, error))
      << error;
  EXPECT_EQ(removed, 1U);
  ASSERT_TRUE(load_registrations(path, loaded, error)) << error;
  EXPECT_TRUE(loaded.empty());
}

TEST_F(TargetTest, ConcurrentRegistryWritesStayConsistent) {
  using namespace gda::cli::services::target;
  const std::string path = gda::cli::platform::path_join(root_, "instances");
  constexpr int kThreads = 8;
  constexpr int kRounds = 8;
  std::vector<std::string> failures(kThreads);
  std::vector<std::thread> threads;
  for (int index = 0; index < kThreads; ++index) {
    const std::string id = "worker-" + std::to_string(index);
    InstanceRegistration record;
    record.instance_id = id;
    record.backend = "godot";
    record.host = "127.0.0.1";
    record.port = 7301 + index;
    record.project = "C:/Users/secret/project";
    record.updated_at = "2026-12-31T08:00:00Z";
    threads.emplace_back([path, index, id, record, &failures]() {
      for (int round = 0; round < kRounds; ++round) {
        std::string error;
        if (!register_instance(path, record, error) || !error.empty()) {
          failures[index] = "register: " + error;
          return;
        }
        if (!mark_instance_stale(path, id, error) || !error.empty()) {
          failures[index] = "mark: " + error;
          return;
        }
        std::size_t removed = 0;
        if (!prune_stale_registrations(path, [](const InstanceRegistration&) { return false; }, removed, error) ||
            !error.empty()) {
          failures[index] = "prune: " + error;
          return;
        }
      }
    });
  }
  for (std::thread& thread : threads) thread.join();
  for (const std::string& failure : failures) EXPECT_TRUE(failure.empty()) << failure;
  for (int index = 0; index < kThreads; ++index) {
    std::string error;
    InstanceRegistration record;
    record.instance_id = "worker-" + std::to_string(index);
    record.backend = "godot";
    record.host = "127.0.0.1";
    record.port = 7301 + index;
    record.project = "C:/Users/secret/project";
    record.updated_at = "2026-12-31T08:00:00Z";
    ASSERT_TRUE(register_instance(path, record, error)) << error;
    EXPECT_TRUE(error.empty());
  }
  std::vector<InstanceRegistration> loaded;
  std::string error;
  ASSERT_TRUE(load_registrations(path, loaded, error)) << error;
  EXPECT_TRUE(error.empty());
  ASSERT_EQ(loaded.size(), 8U);
  std::vector<std::string> ids;
  for (const InstanceRegistration& record : loaded) {
    EXPECT_TRUE(valid_registration(record));
    EXPECT_FALSE(record.stale);
    ids.push_back(record.instance_id);
  }
  std::sort(ids.begin(), ids.end());
  ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  EXPECT_EQ(ids.size(), 8U);
}

TEST_F(TargetTest, UniversalSelectionRejectsAmbiguousBackends) {
  using namespace gda::cli::app::universal;
  using namespace gda::cli::services::target;
  InstanceRegistration first;
  first.instance_id = "godot-1";
  first.backend = "godot";
  first.host = "127.0.0.1";
  first.port = 7301;
  first.updated_at = "2026-12-31T08:00:00Z";
  InstanceRegistration second = first;
  second.instance_id = "blender-1";
  second.backend = "blender";
  second.port = 7302;
  const std::vector<InstanceRegistration> records = {first, second};
  const SelectionResult ambiguous = select_instance(records, "", "");
  EXPECT_EQ(ambiguous.kind, SelectionKind::kAmbiguousBackend);
  EXPECT_EQ(ambiguous.failure.error_code, 8);
  EXPECT_EQ(ambiguous.failure.exit_code, 2);
  EXPECT_EQ(ambiguous.failure.step, 1);
  const SelectionResult selected = select_instance(records, "", "blender");
  EXPECT_EQ(selected.kind, SelectionKind::kOk);
  ASSERT_EQ(selected.matched.size(), 1U);
  EXPECT_EQ(selected.matched.front().instance_id, "blender-1");
}

TEST_F(TargetTest, UniversalCatalogRenderingAndGenerationGuard) {
  using namespace gda::cli::app::universal;
  using namespace gda::cli::model;
    const std::string catalog_text = R"json({"surface":"actions","protocol_version":1,"backend":"godot","confirmation_default":"optional","instance_id":"godot-1","actions":[{"name":"NodeRead","description":"Read a property","confirmation":"optional","input_schema":{"type":"object"},"dimensions":[{"name":"node_property","description":"Property on a scene node","target_required":true,"input_schema":{"type":"object"}}]},{"name":"NodeWrite","description":"Write a property","confirmation":"required","input_schema":{"type":"object"},"dimensions":[]}]})json";
  JsonValue catalog;
  std::string error;
  ASSERT_TRUE(parse_json(catalog_text, catalog, error)) << error;
  DiscoveryFailure failure;
  EXPECT_TRUE(validate_catalog_generation(catalog, "godot-1", failure));
  EXPECT_FALSE(validate_catalog_generation(catalog, "other-1", failure));
  EXPECT_EQ(failure.error_code, 24);
  EXPECT_EQ(failure.exit_code, 2);
  JsonValue listed = render_commands_json(catalog, "0.4.4-dev");
  const JsonValue* version = listed.find("cli_version");
  ASSERT_NE(version, nullptr);
  EXPECT_EQ(version->as_string(), "0.4.4-dev");
  EXPECT_EQ(listed.find("surface")->as_string(), "actions");
  JsonValue help;
  ASSERT_TRUE(render_action_help(catalog, "NodeWrite", help, error)) << error;
  EXPECT_EQ(help.find("confirmation")->as_boolean(), true);
  EXPECT_EQ(help.find("action")->as_string(), "NodeWrite");
  ASSERT_TRUE(render_action_help(catalog, "NodeRead", help, error)) << error;
  EXPECT_EQ(help.find("confirmation")->as_boolean(), false);
  EXPECT_FALSE(render_action_help(catalog, "Unknown", help, error));
  const JsonValue top = render_top_help();
  EXPECT_EQ(top.find("entry")->find("commands --format json")->as_string(),
            "discover the current action catalog as JSON");
  EXPECT_EQ(top.find("entry")->size(), 4U);
}

TEST_F(TargetTest, UniversalLogSegmentRedactsTokensAndPaths) {
  using namespace gda::cli::services::target;
  const std::string line = format_log_line(
      "2026-12-31T08:00:00Z", "godot-1", "godot", "info",
      "gda_token=\"secret-123\" path=/home/user/private/project.godot",
      "00-0123456789abcdef0123456789abcdef-0123456789abcdef-01");
  EXPECT_EQ(line.find("secret-123"), std::string::npos);
  EXPECT_EQ(line.find("/home/user/private"), std::string::npos);
  EXPECT_NE(line.find("REDACTED"), std::string::npos);
  EXPECT_NE(line.find("00-0123456789abcdef0123456789abcdef-0123456789abcdef-01"), std::string::npos);
  const std::string logs_dir = gda::cli::platform::path_join(root_, "logs");
  std::string error;
  ASSERT_TRUE(append_log_segment(logs_dir, log_segment_name("godot-1", "2026-12-31T08:00:00Z"),
                                 line, error))
      << error;
  ASSERT_TRUE(append_log_segment(logs_dir, log_segment_name("godot-1", "2026-12-31T08:00:00Z"),
                                 line, error))
      << error;
  std::vector<std::string> files;
  ASSERT_TRUE(gda::cli::platform::fs_list_directory(logs_dir, files, error)) << error;
  ASSERT_EQ(files.size(), 1U);
  EXPECT_EQ(files.front(), "godot-1-2026-12-31T08_00_00Z.jsonl");
  std::string content;
  ASSERT_TRUE(gda::cli::platform::fs_read_file(
      gda::cli::platform::path_join(logs_dir, files.front()), content, error))
      << error;
  EXPECT_EQ(content.find("secret-123"), std::string::npos);
  EXPECT_EQ(std::count(content.begin(), content.end(), '\n'), 2);
}
TEST_F(TargetTest, LoadRegistrationsTreatsDirectoryAsEmpty) {
  using namespace gda::cli::services::target;
  const std::string dir = gda::cli::platform::path_join(root_, "instances");
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_make_directories(dir, error)) << error;
  std::vector<InstanceRegistration> records;
  ASSERT_TRUE(load_registrations(dir, records, error)) << error;
  EXPECT_TRUE(records.empty());
}
