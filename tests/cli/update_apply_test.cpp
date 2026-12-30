#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/crypto/sha256.hpp"
#include "services/update/apply.hpp"

namespace {

using gda::cli::services::update::ApplyFlags;

std::string temp_root() {
  std::string configured;
  if (gda::cli::platform::env_get_non_empty("GDA_TEST_TMPDIR", configured)) return configured;
  std::string current;
  std::string error;
  if (!gda::cli::platform::fs_current_directory(current, error)) return std::string(".");
  return gda::cli::platform::path_join(current, "gda_test_tmp");
}

std::string helper_path() {
  std::string executable;
  if (!gda::cli::platform::process_executable_path(executable)) return std::string();
  const std::string name = std::string("gda_cli_process_helper") +
                           (gda::cli::platform::path_separator() == '\\' ? ".exe" : "");
  return gda::cli::platform::path_join(gda::cli::platform::path_parent(executable), name);
}

std::string read_hex(const std::string& path) {
  std::string bytes;
  std::string error;
  gda::cli::platform::fs_read_file(path, bytes, error);
  return gda::cli::services::crypto::sha256_hex(bytes);
}

TEST(ApplyFlagsParsing, ParentPidRequiresPlainDigitsInRange) {
  ApplyFlags flags;
  std::string error;
  EXPECT_TRUE(gda::cli::services::update::parse_apply_flags({"--parent-pid", "1234"}, flags, error));
  EXPECT_EQ(flags.parent_pid, 1234);
  for (const char* invalid : {"", "-1", "123abc", "4294967297", " 12", "1e3"}) {
    EXPECT_FALSE(gda::cli::services::update::parse_apply_flags(
        {std::string("--parent-pid=") + invalid}, flags, error))
        << "accepted invalid parent pid: " << invalid;
  }
}
class ApplyTest : public ::testing::Test {
 protected:
  void SetUp() override {
    root_ = gda::cli::platform::path_join(
        temp_root(), "gda-update-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                         std::to_string(gda::cli::platform::clock_now_millis()));
    plugin_root_ = gda::cli::platform::path_join(root_, ".game-develop-autopilot");
    std::string error;
    ASSERT_TRUE(gda::cli::platform::fs_make_directories(plugin_root_, error)) << error;
    const std::string helper = helper_path();
    ASSERT_TRUE(gda::cli::platform::fs_exists(helper)) << "process helper missing";
    std::string bytes;
    ASSERT_TRUE(gda::cli::platform::fs_read_file(helper, bytes, error)) << error;
    target_ = gda::cli::platform::path_join(root_, "gda.exe");
    source_ = gda::cli::platform::path_join(root_, "gda-new.exe");
    ASSERT_TRUE(gda::cli::platform::fs_write_file(target_, bytes, error)) << error;
    std::string tampered = bytes;
    tampered += "updated";
    ASSERT_TRUE(gda::cli::platform::fs_write_file(source_, tampered, error)) << error;
  }

  void TearDown() override {
    std::string error;
    gda::cli::platform::fs_remove_tree(root_, error);
  }

  ApplyFlags flags(const std::string& expected) {
    ApplyFlags value;
    value.source = source_;
    value.target = target_;
    value.expected_version = expected;
    value.expected_sha256 = read_hex(source_);
    return value;
  }

  std::string root_;
  std::string plugin_root_;
  std::string target_;
  std::string source_;
};


TEST_F(ApplyTest, RejectsSourceShaMismatch) {
  ApplyFlags bad = flags("4.7");
  bad.expected_sha256 = read_hex(target_);
  const std::string before = read_hex(target_);
  EXPECT_EQ(gda::cli::services::update::apply_update(bad, plugin_root_, target_, 0), 2);
  EXPECT_EQ(read_hex(target_), before);
}

TEST_F(ApplyTest, RejectsMissingExpectedSha) {
  ApplyFlags missing = flags("4.7");
  missing.expected_sha256.clear();
  EXPECT_EQ(gda::cli::services::update::apply_update(missing, plugin_root_, target_, 0), 2);
}
}  // namespace

TEST_F(ApplyTest, ReplacesTheBinaryAndVerifiesTheVersion) {
  const std::string before = read_hex(target_);
  const int code = gda::cli::services::update::apply_update(
      flags("4.7"), plugin_root_, target_, 0);
  EXPECT_EQ(code, 0);
  EXPECT_NE(read_hex(target_), before);
  EXPECT_EQ(read_hex(target_), read_hex(source_));
}

TEST_F(ApplyTest, RollsBackWhenTheVersionDoesNotMatch) {
  const std::string before = read_hex(target_);
  const int code = gda::cli::services::update::apply_update(
      flags("9.9"), plugin_root_, target_, 0);
  EXPECT_EQ(code, 1);
  EXPECT_EQ(read_hex(target_), before);
  const std::string result_path = gda::cli::services::update::update_result_path(plugin_root_);
  std::string text;
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_read_file(result_path, text, error)) << error;
  gda::cli::model::JsonValue document;
  std::string parse_error;
  ASSERT_TRUE(gda::cli::model::parse_json(text, document, parse_error)) << parse_error;
  const gda::cli::model::JsonValue* rollback = document.find("rollback");
  ASSERT_NE(rollback, nullptr);
  const gda::cli::model::JsonValue* performed = rollback->find("performed");
  ASSERT_NE(performed, nullptr);
  EXPECT_TRUE(performed->as_boolean());
}

TEST_F(ApplyTest, FailedFirstInstallDoesNotReportRestoringAnAbsentBinary) {
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_remove_file(target_, error)) << error;
  EXPECT_EQ(gda::cli::services::update::apply_update(flags("9.9"), plugin_root_, target_, 0), 1);
  EXPECT_FALSE(gda::cli::platform::fs_exists(target_));
  std::string text;
  ASSERT_TRUE(gda::cli::platform::fs_read_file(
      gda::cli::services::update::update_result_path(plugin_root_), text, error)) << error;
  gda::cli::model::JsonValue document;
  ASSERT_TRUE(gda::cli::model::parse_json(text, document, error)) << error;
  const auto* rollback = document.find("rollback");
  ASSERT_NE(rollback, nullptr);
  const auto* performed = rollback->find("performed");
  ASSERT_NE(performed, nullptr);
  EXPECT_FALSE(performed->as_boolean());
}

TEST_F(ApplyTest, ParentTimeoutLeavesProcessAndTargetUntouched) {
  using namespace gda::cli::platform;
  ProcessLaunch request;
  request.executable = helper_path();
  request.arguments = {"sleep", "1500"};
  const auto child = process_launch(request);
  ASSERT_TRUE(child.started) << child.error;
  const auto before = read_hex(target_);
  EXPECT_FALSE(gda::cli::services::update::wait_for_parent(child.pid, 50));
  EXPECT_EQ(before, read_hex(target_));
  EXPECT_TRUE(process_is_alive(child.pid));
  int code = -1;
  EXPECT_TRUE(process_wait_for(child.pid, 10000, code));
  EXPECT_EQ(code, 0);
  process_reap(child.pid);
}


TEST_F(ApplyTest, FailedVersionLaunchRemovesVersionOutputLog) {
  std::string error;
  std::string bytes;
  ASSERT_TRUE(gda::cli::platform::fs_read_file(source_, bytes, error)) << error;
  bytes = "not-an-executable";
  ASSERT_TRUE(gda::cli::platform::fs_write_file(source_, bytes, error)) << error;
  ApplyFlags broken = flags("4.7");
  EXPECT_EQ(gda::cli::services::update::apply_update(broken, plugin_root_, target_, 0), 1);
  std::vector<std::string> entries;
  ASSERT_TRUE(gda::cli::platform::fs_list_directory(root_, entries, error)) << error;
  for (const auto& entry : entries) {
    EXPECT_EQ(entry.find(".gda-version-"), std::string::npos) << entry;
  }
}

TEST_F(ApplyTest, FailedReplaceRemovesStagedBinary) {
  using namespace gda::cli::platform;
  std::string error;
  ASSERT_TRUE(fs_remove_file(target_, error)) << error;
  ASSERT_TRUE(fs_make_directories(target_, error)) << error;
  EXPECT_EQ(gda::cli::services::update::apply_update(flags("4.7"), plugin_root_, target_, 0), 1);
  std::vector<std::string> entries;
  ASSERT_TRUE(fs_list_directory(root_, entries, error)) << error;
  for (const auto& entry : entries) {
    EXPECT_EQ(entry.find(".gda.exe-new-"), std::string::npos) << entry;
  }
}

TEST_F(ApplyTest, CleanupSkipsArtifactsOwnedByLiveProcess) {
  using namespace gda::cli::platform;
  const std::string pid = std::to_string(process_current_pid());
  const std::string live_new = path_join(root_, ".gda.exe-new-" + pid);
  const std::string live_old = path_join(root_, "gda.exe.old-" + pid + "-123");
  const std::string stale_new = path_join(root_, ".gda.exe-new-2147483647");
  const std::string stale_old = path_join(root_, "gda.exe.old-2147483647");
  std::string error;
  for (const auto& path : {live_new, live_old, stale_new, stale_old}) {
    ASSERT_TRUE(fs_write_file(path, "x", error)) << error;
  }
  std::vector<std::string> removed;
  EXPECT_EQ(gda::cli::services::update::cleanup_stale_update_artifacts(target_, removed), 2);
  EXPECT_TRUE(fs_exists(live_new));
  EXPECT_TRUE(fs_exists(live_old));
  EXPECT_FALSE(fs_exists(stale_new));
  EXPECT_FALSE(fs_exists(stale_old));
  ASSERT_TRUE(fs_write_file(stale_new, "x", error)) << error;
  EXPECT_EQ(gda::cli::services::update::cleanup_stale_new_files(target_), 1);
  EXPECT_TRUE(fs_exists(live_new));
  EXPECT_FALSE(fs_exists(stale_new));
}

TEST_F(ApplyTest, RejectsNonzeroParentPidArgumentThatBypassesParentCheck) {
  using namespace gda::cli::platform;
  ProcessLaunch request;
  request.executable = helper_path();
  request.arguments = {"sleep", "1500"};
  const auto child = process_launch(request);
  ASSERT_TRUE(child.started) << child.error;
  const auto before = read_hex(target_);
  ApplyFlags mismatched = flags("4.7");
  mismatched.parent_pid = child.pid;
  EXPECT_EQ(gda::cli::services::update::apply_update(mismatched, plugin_root_, target_, 0, 50), 2);
  ApplyFlags bypass = flags("4.7");
  EXPECT_EQ(gda::cli::services::update::apply_update(bypass, plugin_root_, target_, child.pid, 50), 2);
  EXPECT_EQ(before, read_hex(target_));
  int code = -1;
  EXPECT_TRUE(process_wait_for(child.pid, 10000, code));
  process_reap(child.pid);
}

TEST_F(ApplyTest, RejectsSkipVerifyAndMismatchedTargets) {
  ApplyFlags skip = flags("4.7");
  skip.skip_verify = true;
  EXPECT_EQ(gda::cli::services::update::apply_update(skip, plugin_root_, target_,
                                                     0),
            2);
  ApplyFlags wrong_target = flags("4.7");
  wrong_target.target = gda::cli::platform::path_join(root_, "other.exe");
  EXPECT_EQ(gda::cli::services::update::apply_update(wrong_target, plugin_root_, target_,
                                                     0),
            2);
}

TEST_F(ApplyTest, CleansStaleArtifactsBeforeTheNextUpdate) {
  std::string error;
  const std::string stale_new = gda::cli::platform::path_join(root_, ".gda.exe-new-2147483647");
  const std::string stale_old = gda::cli::platform::path_join(root_, "gda.exe.old-2147483647");
  ASSERT_TRUE(gda::cli::platform::fs_write_file(stale_new, "x", error)) << error;
  ASSERT_TRUE(gda::cli::platform::fs_write_file(stale_old, "x", error)) << error;
  std::vector<std::string> removed;
  EXPECT_EQ(gda::cli::services::update::cleanup_stale_update_artifacts(target_, removed), 2);
  EXPECT_FALSE(gda::cli::platform::fs_exists(stale_new));
  EXPECT_FALSE(gda::cli::platform::fs_exists(stale_old));
  EXPECT_EQ(gda::cli::services::update::apply_update(
                flags("4.7"), plugin_root_, target_, 0),
            0);
}


TEST_F(ApplyTest, ResultDocumentStartedAtPrecedesParentWait) {
  using namespace gda::cli::platform;
  const std::int64_t parent = process_parent_pid();
  ApplyFlags pending = flags("4.7");
  pending.parent_pid = parent;
  EXPECT_EQ(gda::cli::services::update::apply_update(pending, plugin_root_, target_, 0, 150), 1);
  std::string text, error;
  ASSERT_TRUE(fs_read_file(gda::cli::services::update::update_result_path(plugin_root_), text, error)) << error;
  gda::cli::model::JsonValue document;
  ASSERT_TRUE(gda::cli::model::parse_json(text, document, error)) << error;
  std::int64_t started = 0, finished = 0;
  ASSERT_TRUE(clock_parse_iso_millis(document.find("started_at")->as_string(), started));
  ASSERT_TRUE(clock_parse_iso_millis(document.find("finished_at")->as_string(), finished));
  EXPECT_GE(finished - started, 80);
}

TEST_F(ApplyTest, ReportsWriteResultFailureAndCleansTemp) {
  using namespace gda::cli::platform;
  std::string error;
  ASSERT_TRUE(fs_write_file(path_join(plugin_root_, "cache"), "blocking", error)) << error;
  EXPECT_NE(gda::cli::services::update::apply_update(flags("4.7"), plugin_root_, target_, 0), 0);
  std::vector<std::string> entries;
  ASSERT_TRUE(fs_list_directory(plugin_root_, entries, error)) << error;
  for (const std::string& entry : entries) EXPECT_EQ(entry.find(".tmp"), std::string::npos) << entry;
}

TEST_F(ApplyTest, GuardsPostUpdateLogReadAndWriteErrors) {
  using namespace gda::cli::platform;
  const std::string self(__FILE__);
  const std::string root = path_parent(path_parent(path_parent(self)));
  const std::string source_path = path_join(path_join(root, "src"),
      path_join(path_join("cli", "services"), path_join("update", "apply.cpp")));
  std::string source, error;
  ASSERT_TRUE(fs_read_file(source_path, source, error)) << error;
  EXPECT_NE(source.find("if (!gda::cli::platform::fs_read_file(flags.log_path, existing, read_error))"), std::string::npos);
  EXPECT_NE(source.find("if (!gda::cli::platform::fs_write_file(flags.log_path, existing, write_error))"), std::string::npos);
#ifndef _WIN32
  ApplyFlags pending = flags("4.7");
  pending.log_path = path_join(root_, "update.log");
  ASSERT_TRUE(fs_write_file(pending.log_path, "prior entry\n", error)) << error;
  ASSERT_EQ(::chmod(pending.log_path.c_str(), 0200), 0);
  EXPECT_EQ(gda::cli::services::update::apply_update(pending, plugin_root_, target_, 0), 0);
  ASSERT_EQ(::chmod(pending.log_path.c_str(), 0600), 0);
  std::string log_text;
  ASSERT_TRUE(fs_read_file(pending.log_path, log_text, error)) << error;
  EXPECT_NE(log_text.find("prior entry"), std::string::npos);
#endif
}
