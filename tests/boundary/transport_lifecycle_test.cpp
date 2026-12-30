#include "core/command_queue.hpp"
#include "support/test_temp.hpp"
#include "core/server_context.hpp"
#include "core/storage/instance_registry.hpp"
#include "core/transport/ipc_endpoint.hpp"
#include "core/transport/api_token.hpp"
#include "core/transport/ipc_transport.hpp"
#include "core/transport/ipc_waiters.hpp"
#include "core/transport/port_recovery.hpp"
#include "core/transport/transport_lifecycle.hpp"
#include "util/json_value.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#endif

using game_develop_autopilot::InstanceRecord;
using game_develop_autopilot::port_recovery::RecoveryPlan;
using game_develop_autopilot::port_recovery::ResidualInstance;
using game_develop_autopilot::port_recovery::build_hint;
using game_develop_autopilot::port_recovery::describe;
using game_develop_autopilot::transport_lifecycle::FinalWorkerOutcome;
using game_develop_autopilot::transport_lifecycle::ShutdownMode;
using game_develop_autopilot::transport_lifecycle::StopOutcome;
using game_develop_autopilot::transport_lifecycle::WorkerPhase;
using game_develop_autopilot::transport_lifecycle::count_reapable;
using game_develop_autopilot::transport_lifecycle::remaining_after_reap;
using game_develop_autopilot::transport_lifecycle::should_reap;
using game_develop_autopilot::transport_lifecycle::worker_accepts_job;
using game_develop_autopilot::transport_lifecycle::worker_budget_left;
using game_develop_autopilot::transport_lifecycle::worker_final_outcome;
using game_develop_autopilot::transport_lifecycle::worker_owns_inflight_release;
using game_develop_autopilot::transport_lifecycle::worker_phase;
using game_develop_autopilot::transport_lifecycle::worker_stop_outcome;
using game_develop_autopilot::transport_lifecycle::worker_stop_requested;

namespace {

constexpr int64_t kGraceBudgetMs = 2000;

class ScopedEnv {
public:
  ScopedEnv(const char *name, const std::string &value) : name_(name) {
    const char *previous = std::getenv(name);
    if (previous != nullptr) {
      previous_ = previous;
      had_previous_ = true;
    }
    set(value);
  }
  ~ScopedEnv() {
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
  ScopedEnv(const ScopedEnv &) = delete;
  ScopedEnv &operator=(const ScopedEnv &) = delete;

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

InstanceRecord make_record(const std::string &instance_id, int port, int pid,
                            const std::string &project_path) {
  InstanceRecord record;
  record.instance_id = instance_id;
  record.port = port;
  record.pid = pid;
  record.project_path = project_path;
  return record;
}

template <typename Predicate>
bool wait_until(const Predicate &done) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(3000);
  while (std::chrono::steady_clock::now() < deadline) {
    if (done()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return done();
}

} // namespace

TEST(TransportLifecycleTest, PhaseTracksFinishedBeforeExecuting) {
  EXPECT_EQ(worker_phase(true, false), WorkerPhase::kFinished);
  EXPECT_EQ(worker_phase(true, true), WorkerPhase::kFinished);
  EXPECT_EQ(worker_phase(false, true), WorkerPhase::kExecuting);
  EXPECT_EQ(worker_phase(false, false), WorkerPhase::kRunning);
}

TEST(TransportLifecycleTest, StopFlagBlocksNewJobs) {
  EXPECT_TRUE(worker_accepts_job(false));
  EXPECT_FALSE(worker_accepts_job(true));
}

TEST(TransportLifecycleTest, BudgetComparisonIsExclusive) {
  EXPECT_TRUE(worker_budget_left(0, kGraceBudgetMs));
  EXPECT_TRUE(worker_budget_left(kGraceBudgetMs - 1, kGraceBudgetMs));
  EXPECT_FALSE(worker_budget_left(kGraceBudgetMs, kGraceBudgetMs));
  EXPECT_FALSE(worker_budget_left(kGraceBudgetMs + 1, kGraceBudgetMs));
}

TEST(TransportLifecycleTest, WorkerFinishedWithinBudgetIsJoined) {
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kGraceful, WorkerPhase::kFinished,
                                0, kGraceBudgetMs),
            StopOutcome::kJoin);
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kGraceful, WorkerPhase::kFinished,
                                kGraceBudgetMs, kGraceBudgetMs),
            StopOutcome::kJoin);
}

TEST(TransportLifecycleTest, WorkerStillRunningWithinBudgetKeepsWaiting) {
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kGraceful, WorkerPhase::kRunning,
                                0, kGraceBudgetMs),
            StopOutcome::kKeepWaiting);
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kGraceful, WorkerPhase::kExecuting,
                                kGraceBudgetMs - 1, kGraceBudgetMs),
            StopOutcome::kKeepWaiting);
}

TEST(TransportLifecycleTest, WorkerOverBudgetIsParkedOnGracefulShutdown) {
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kGraceful, WorkerPhase::kExecuting,
                                kGraceBudgetMs, kGraceBudgetMs),
            StopOutcome::kPark);
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kGraceful, WorkerPhase::kRunning,
                                kGraceBudgetMs * 3, kGraceBudgetMs),
            StopOutcome::kPark);
}

TEST(TransportLifecycleTest, FinalShutdownJoinsInsteadOfParking) {
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kFinal, WorkerPhase::kExecuting,
                                kGraceBudgetMs, kGraceBudgetMs),
            StopOutcome::kJoinBlocking);
  EXPECT_EQ(worker_stop_outcome(ShutdownMode::kFinal, WorkerPhase::kRunning,
                                kGraceBudgetMs * 3, kGraceBudgetMs),
            StopOutcome::kJoinBlocking);
}

TEST(TransportLifecycleTest, ReapOnlyAcceptsFinishedWorkers) {
  EXPECT_TRUE(should_reap(true));
  EXPECT_FALSE(should_reap(false));
}

TEST(TransportLifecycleTest, ParkedContainerClearsAfterReap) {
  const std::vector<bool> finished_flags = {true, true, false};
  EXPECT_EQ(count_reapable(finished_flags), 2u);
  EXPECT_EQ(remaining_after_reap(finished_flags.size(), 2u), 1u);
  EXPECT_EQ(remaining_after_reap(finished_flags.size(),
                                 count_reapable(finished_flags)),
            1u);
  const std::vector<bool> all_finished = {true, true, true};
  EXPECT_EQ(remaining_after_reap(all_finished.size(),
                                 count_reapable(all_finished)),
            0u);
}

TEST(TransportLifecycleTest, EmptyParkedContainerReapsToZero) {
  const std::vector<bool> finished_flags = {};
  EXPECT_EQ(count_reapable(finished_flags), 0u);
  EXPECT_EQ(remaining_after_reap(0u, 0u), 0u);
}

TEST(IpcWaiterSetTest, CancelRejectsNewWaitersAndJoinWaitsForCompletion) {
  game_develop_autopilot::IpcWaiterSet waiters;
  waiters.open();
  std::promise<void> release;
  auto release_future = release.get_future().share();
  std::atomic<bool> started{false};
  std::atomic<bool> observed_cancel{false};
  std::shared_ptr<std::atomic<bool>> cancellation;

  ASSERT_TRUE(waiters.spawn(
      [&](const game_develop_autopilot::IpcWaiterSet::CancellationToken &cancelled) {
        cancellation = cancelled;
        started.store(true, std::memory_order_release);
        release_future.wait();
        observed_cancel.store(cancelled->load(std::memory_order_acquire),
                              std::memory_order_release);
      }));
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::seconds(2);
  while (!started.load(std::memory_order_acquire) &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  ASSERT_TRUE(started.load(std::memory_order_acquire));
  ASSERT_NE(cancellation, nullptr);
  EXPECT_EQ(waiters.size(), 1u);

  waiters.cancel();
  EXPECT_TRUE(cancellation->load(std::memory_order_acquire));
  EXPECT_FALSE(waiters.spawn([](const auto &) {}));
  release.set_value();
  waiters.join();

  EXPECT_TRUE(observed_cancel.load(std::memory_order_acquire));
  EXPECT_EQ(waiters.size(), 0u);
}

TEST(ServerContextRefusalTest, LegacyTransportEnvIsRejectedWithStructuredError) {
  const std::filesystem::path home =
      std::filesystem::temp_directory_path() /
      ("gda-t05-rollback-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::filesystem::remove_all(home);
  ScopedEnv home_env("GDA_HOME", home.string());
  ScopedEnv multi_env("GDA_ALLOW_MULTI_INSTANCE", "1");
  ScopedEnv host_env("GDA_HOST", "127.0.0.1");
  ScopedEnv port_env("GDA_PORT", "9527");

  game_develop_autopilot::ipc_transport::ipc_transport_instance().stop();

  game_develop_autopilot::CommandQueue queue;
  game_develop_autopilot::ServerContext context(queue);
  EXPECT_FALSE(context.start());
  EXPECT_FALSE(context.is_running());
  game_develop_autopilot::util::JsonValue error_doc;
  ASSERT_NO_THROW(error_doc = game_develop_autopilot::util::JsonValue::Parse(
                      context.last_error()));
  const game_develop_autopilot::util::JsonValue *code = error_doc.Find("code");
  ASSERT_NE(code, nullptr);
  EXPECT_EQ(code->GetString(), "transport_env_refused");
  EXPECT_NE(context.last_error().find("GDA_PORT"), std::string::npos);
  EXPECT_NE(context.last_error().find("GDA_HOST"), std::string::npos);
  EXPECT_FALSE(
      game_develop_autopilot::ipc_transport::ipc_transport_instance().is_listening());

  EXPECT_FALSE(context.start());
  EXPECT_FALSE(context.is_running());
  EXPECT_FALSE(
      game_develop_autopilot::ipc_transport::ipc_transport_instance().is_listening());
  context.stop();
  std::filesystem::remove_all(home);
}

TEST(ServerContextRefusalTest, TokenGenerationFailureRefusesStart) {
  const std::filesystem::path home =
      std::filesystem::temp_directory_path() /
      ("gda-token-fail-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::filesystem::remove_all(home);
  ScopedEnv home_env("GDA_HOME", home.string());
  ScopedEnv multi_env("GDA_ALLOW_MULTI_INSTANCE", "1");
  game_develop_autopilot::ipc_transport::ipc_transport_instance().stop();
  game_develop_autopilot::api_token::register_random_bytes(
      [](uint8_t *, size_t) { return false; });
  game_develop_autopilot::CommandQueue queue;
  game_develop_autopilot::ServerContext context(queue);
  const bool started = context.start();
  game_develop_autopilot::api_token::register_random_bytes(
      game_develop_autopilot::api_token::RandomBytesFn{});
  EXPECT_FALSE(started);
  EXPECT_FALSE(context.is_running());
  EXPECT_FALSE(
      game_develop_autopilot::ipc_transport::ipc_transport_instance().is_listening());
  context.stop();
  std::filesystem::remove_all(home);
}
static const std::string kProject = "fixtures/proj";
static const std::string kWorkProject = "fixtures/work/proj";
static constexpr char kTestCredential[] = "token";

TEST(PortRecoveryTest, SameProjectPathIgnoresSeparatorStyle) {
#ifdef _WIN32
  EXPECT_TRUE(game_develop_autopilot::port_recovery::same_project_path(
      kProject + "/app", "fixtures\\proj\\app"));
#endif
  EXPECT_TRUE(game_develop_autopilot::port_recovery::same_project_path(
      kProject + "/app/", kProject + "/app"));
  EXPECT_FALSE(game_develop_autopilot::port_recovery::same_project_path(
      kProject + "/app", kProject + "/other"));
  EXPECT_FALSE(game_develop_autopilot::port_recovery::same_project_path("", kProject));
}

TEST(PortRecoveryTest, KeepsOnlyRecordsOfTheSameProject) {
  const std::vector<InstanceRecord> records = {
      make_record("gda-a", 9527, 111, kProject),
      make_record("gda-b", 9528, 222, "fixtures/other"),
  };
  const RecoveryPlan plan = game_develop_autopilot::port_recovery::analyze(
      records, kProject, 999, [](int) { return false; });
  ASSERT_EQ(plan.stale.size(), 1u);
  EXPECT_EQ(plan.stale.front().instance_id, "gda-a");
  EXPECT_TRUE(plan.live.empty());
}

TEST(PortRecoveryTest, SplitsStaleAndLiveRegistrations) {
  const std::vector<InstanceRecord> records = {
      make_record("gda-dead", 9527, 111, kProject),
      make_record("gda-live", 9528, 222, kProject),
  };
  const RecoveryPlan plan = game_develop_autopilot::port_recovery::analyze(
      records, kProject, 999, [](int pid) { return pid == 222; });
  ASSERT_EQ(plan.stale.size(), 1u);
  EXPECT_EQ(plan.stale.front().instance_id, "gda-dead");
  ASSERT_EQ(plan.live.size(), 1u);
  EXPECT_EQ(plan.live.front().instance_id, "gda-live");
  EXPECT_TRUE(plan.live.front().alive);
}

TEST(PortRecoveryTest, SkipsTheCurrentProcessRecord) {
  const std::vector<InstanceRecord> records = {
      make_record("gda-self", 9527, 999, kProject),
  };
  const RecoveryPlan plan = game_develop_autopilot::port_recovery::analyze(
      records, kProject, 999, [](int) { return true; });
  EXPECT_TRUE(plan.stale.empty());
  EXPECT_TRUE(plan.live.empty());
}

TEST(PortRecoveryTest, HintStaysEmptyWithoutResidualRecords) {
  const RecoveryPlan plan;
  EXPECT_TRUE(build_hint(plan).empty());
}

TEST(PortRecoveryTest, HintNamesResidualRecordsWithoutLeakingTokens) {
  const std::vector<InstanceRecord> records = {
      make_record("gda-dead", 9527, 111, kProject),
      make_record("gda-live", 9528, 222, kProject),
  };
  const RecoveryPlan plan = game_develop_autopilot::port_recovery::analyze(
      records, kProject, 999, [](int pid) { return pid == 222; });
  const std::string hint = build_hint(plan);
  EXPECT_NE(hint.find("gda-dead"), std::string::npos);
  EXPECT_NE(hint.find("gda-live"), std::string::npos);
  EXPECT_NE(hint.find("endpoint is unreachable"), std::string::npos);
  EXPECT_EQ(hint.find("super-secret-token"), std::string::npos);
  EXPECT_EQ(hint.find("another-secret-token"), std::string::npos);
}

TEST(PortRecoveryTest, DescribesResidualInstanceWithoutToken) {
  ResidualInstance residual;
  residual.instance_id = "gda-x";
  residual.pid = 42;
  const std::string text = describe(residual);
  EXPECT_NE(text.find("gda-x"), std::string::npos);
  EXPECT_NE(text.find("42"), std::string::npos);
  EXPECT_EQ(text.find("9527"), std::string::npos);
}

TEST(TransportLifecycleTest, FinalOutcomeJoinsOnlyFinishedWorkers) {
  EXPECT_EQ(worker_final_outcome(true), FinalWorkerOutcome::kJoin);
  EXPECT_EQ(worker_final_outcome(false), FinalWorkerOutcome::kForceAbandon);
}

TEST(TransportLifecycleTest, StopRequestCombinesClosedAndForceFlags) {
  EXPECT_FALSE(worker_stop_requested(false, false));
  EXPECT_TRUE(worker_stop_requested(true, false));
  EXPECT_TRUE(worker_stop_requested(false, true));
  EXPECT_TRUE(worker_stop_requested(true, true));
}

TEST(TransportLifecycleTest, InflightReleaseIsExactlyOnce) {
  EXPECT_TRUE(worker_owns_inflight_release(false));
  EXPECT_FALSE(worker_owns_inflight_release(true));
  bool released = false;
  size_t releases = 0;
  auto claim = [&]() {
    if (!worker_owns_inflight_release(released)) {
      return false;
    }
    released = true;
    ++releases;
    return true;
  };
  EXPECT_TRUE(claim());
  EXPECT_FALSE(claim());
  EXPECT_FALSE(claim());
  EXPECT_EQ(releases, 1u);
}
TEST(IpcWaiterSetTest, ExceptionHandlerReturnsInflightAndReportsFailure) {
  game_develop_autopilot::IpcWaiterSet waiters;
  waiters.open();
  std::atomic<int> reports{0};
  std::promise<void> release;
  std::shared_future<void> future = release.get_future().share();
  std::atomic<bool> started{false};
  ASSERT_TRUE(waiters.spawn(
      [&](const auto &) {
        started.store(true, std::memory_order_release);
        future.wait();
        throw std::runtime_error("boom");
      },
      [&]() { reports.fetch_add(1, std::memory_order_relaxed); }));
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::seconds(2);
  while (!started.load(std::memory_order_acquire) &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  ASSERT_TRUE(started.load(std::memory_order_acquire));
  release.set_value();
  waiters.join();
  EXPECT_EQ(reports.load(std::memory_order_relaxed), 1);
  EXPECT_EQ(waiters.size(), 0u);
}

namespace {

std::string owned_socket_path(const std::filesystem::path &dir, int pid,
                              const std::string &suffix) {
  return game_develop_autopilot::ipc_endpoint::derive_socket_path(
      "proj", kWorkProject, dir.string(), dir.string(), pid, suffix);
}

#ifndef _WIN32
std::pair<std::uint64_t, std::uint64_t> socket_identity(
    const std::string &path) {
  struct stat info{};
  if (::stat(path.c_str(), &info) != 0) {
    return {0, 0};
  }
  return {static_cast<std::uint64_t>(info.st_dev),
          static_cast<std::uint64_t>(info.st_ino)};
}
#endif

} // namespace

#ifndef _WIN32

TEST(IpcOwnershipTest, TwoInstancesListenOnDistinctOwnedSockets) {
  const std::filesystem::path dir =
      gda_test::short_temp_root() /
      ("gda-t09-two-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::string first = owned_socket_path(dir, 1111, "aaaaaaaa");
  const std::string second = owned_socket_path(dir, 2222, "bbbbbbbb");
  ASSERT_NE(first, second);

  game_develop_autopilot::ipc_transport::IpcTransport transport_a;
  game_develop_autopilot::ipc_transport::IpcTransport transport_b;
  std::string error;
  ASSERT_TRUE(transport_a.listen_unix(first, "token-a", error)) << error;
  ASSERT_TRUE(transport_b.listen_unix(second, "token-b", error)) << error;
  EXPECT_TRUE(std::filesystem::exists(first));
  EXPECT_TRUE(std::filesystem::exists(second));
  EXPECT_NE(transport_a.bound_dev(), 0u);
  EXPECT_NE(transport_a.bound_ino(), 0u);
  EXPECT_NE(socket_identity(first), socket_identity(second));

  transport_a.stop();
  EXPECT_FALSE(std::filesystem::exists(first));
  EXPECT_TRUE(std::filesystem::exists(second));
  EXPECT_TRUE(transport_b.is_listening());
  transport_b.stop();
  EXPECT_FALSE(std::filesystem::exists(second));
  std::filesystem::remove_all(dir, ec);
}

TEST(IpcOwnershipTest, StopDoesNotRemoveReplacedInode) {
  const std::filesystem::path dir =
      gda_test::short_temp_root() /
      ("gda-t09-inode-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::string path = owned_socket_path(dir, 3333, "cccccccc");
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_unix(path, kTestCredential, error)) << error;
  const auto original = socket_identity(path);
  std::filesystem::remove(path, ec);
  std::ofstream replacement(path, std::ios::binary);
  replacement << "other-owner";
  replacement.close();
  EXPECT_NE(socket_identity(path), original);
  transport.stop();
  EXPECT_TRUE(std::filesystem::exists(path));
  std::filesystem::remove_all(dir, ec);
}

TEST(IpcOwnershipTest, DeadPidCleanupRemovesOnlyItsOwnSocket) {
  const std::filesystem::path home =
      gda_test::short_temp_root() /
      ("gda-t09-deadpid-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  const std::filesystem::path dir = home / "run";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  ScopedEnv home_env("GDA_HOME", home.string());

  const std::filesystem::path project = home / "WorkProject";
  std::filesystem::create_directories(project / ".gda" / "instances", ec);
  {
    std::ofstream marker(project / ".gda" / "install.json", std::ios::binary);
    marker << "{\"schema_version\":1,\"scope\":\"project\",\"version\":\"dev\"}";
  }
  const std::string project_text = project.u8string();

  const std::string path = owned_socket_path(dir, 999999, "dddddddd");
  game_develop_autopilot::ipc_transport::IpcTransport transport;
  std::string error;
  ASSERT_TRUE(transport.listen_unix(path, kTestCredential, error)) << error;
  const auto identity = socket_identity(path);

  game_develop_autopilot::InstanceRecord dead;
  dead.instance_id = "gda-dead-owner";
  dead.port = 9527;
  dead.pid = 999999;
  dead.project_path = project_text;
  dead.endpoints.ipc.kind = "unix";
  dead.endpoints.ipc.path = path;
  dead.endpoints.ipc.token = kTestCredential;
  dead.endpoints.ipc.dev = identity.first;
  dead.endpoints.ipc.ino = identity.second;
  dead.endpoints.ipc.pid = dead.pid;
  dead.endpoints.ipc.created_at = 1000;
  dead.endpoints.ipc.present = true;
  ASSERT_TRUE(game_develop_autopilot::InstanceRegistry::write(dead));

  EXPECT_EQ(game_develop_autopilot::port_recovery::cleanup_stale_for_start(
                dead.project_path, 123456),
            1u);
  EXPECT_FALSE(std::filesystem::exists(path));
  EXPECT_TRUE(game_develop_autopilot::InstanceRegistry::list_all().empty());
  transport.stop();

  const std::string live_path = owned_socket_path(dir, 123456, "eeeeeeee");
  game_develop_autopilot::ipc_transport::IpcTransport live;
  ASSERT_TRUE(live.listen_unix(live_path, kTestCredential, error)) << error;
  game_develop_autopilot::InstanceRecord live_record;
  live_record.instance_id = "gda-live-owner";
  live_record.port = 9528;
  live_record.pid = 123456;
  live_record.project_path = dead.project_path;
  live_record.endpoints.ipc.kind = "unix";
  live_record.endpoints.ipc.path = live_path;
  live_record.endpoints.ipc.token = kTestCredential;
  live_record.endpoints.ipc.dev = live.bound_dev();
  live_record.endpoints.ipc.ino = live.bound_ino();
  live_record.endpoints.ipc.pid = live_record.pid;
  live_record.endpoints.ipc.present = true;
  ASSERT_TRUE(game_develop_autopilot::InstanceRegistry::write(live_record));
  EXPECT_EQ(game_develop_autopilot::port_recovery::cleanup_stale_for_start(
                dead.project_path, 123456),
            0u);
  EXPECT_TRUE(std::filesystem::exists(live_path));
  game_develop_autopilot::InstanceRegistry::remove(live_record.instance_id);
  live.stop();
  std::filesystem::remove_all(home, ec);
}

#endif

TEST(IpcOwnershipTest, RegistryRoundTripsOwnershipFields) {
  const std::filesystem::path home =
      gda_test::test_temp_root() /
      ("gda-t09-record-" +
       std::to_string(std::chrono::steady_clock::now()
                          .time_since_epoch()
                          .count()));
  std::error_code ec;
  std::filesystem::create_directories(home, ec);
  ScopedEnv home_env("GDA_HOME", home.string());
  const std::filesystem::path project = home / "WorkProject";
  std::filesystem::create_directories(project / ".gda" / "instances", ec);
  {
    std::ofstream marker(project / ".gda" / "install.json", std::ios::binary);
    marker << "{\"schema_version\":1,\"scope\":\"project\",\"version\":\"dev\"}";
  }
  const std::string project_text = project.u8string();
  game_develop_autopilot::InstanceRecord record = make_record(
      "gda-owner", 9527, 4242, project_text);
  record.endpoints.ipc.kind = "tcp";
  record.endpoints.ipc.host = "127.0.0.1";
  record.endpoints.ipc.port = 12345;
  record.endpoints.ipc.dev = 12;
  record.endpoints.ipc.ino = 34;
  record.endpoints.ipc.pid = 4242;
  record.endpoints.ipc.created_at = 987654;
  record.endpoints.ipc.present = true;
  ASSERT_TRUE(game_develop_autopilot::InstanceRegistry::write(record));
  const std::vector<game_develop_autopilot::InstanceRecord> records =
      game_develop_autopilot::InstanceRegistry::list_all(project_text);
  ASSERT_EQ(records.size(), 1u);
  EXPECT_EQ(records.front().endpoints.ipc.dev, 12u);
  EXPECT_EQ(records.front().endpoints.ipc.ino, 34u);
  EXPECT_EQ(records.front().endpoints.ipc.pid, 4242);
  EXPECT_EQ(records.front().endpoints.ipc.created_at, 987654);
  game_develop_autopilot::InstanceRegistry::remove(record.instance_id, project_text);
  std::filesystem::remove_all(home, ec);
}
