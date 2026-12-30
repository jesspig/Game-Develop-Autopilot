#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "app/commands/log_tail.hpp"
#include "app/test_command.hpp"
#include "spec/parse_options.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "model/json_parse.hpp"
#include "model/json_value.hpp"
#include "platform/platform.hpp"
#include "platform/process.hpp"
#include "services/gcp/request.hpp"
#include "services/journal/cli_operation_log.hpp"

namespace {

using gda::cli::model::JsonValue;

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

std::string read_file(const std::string& path) {
  std::string text;
  std::string error;
  if (!gda::cli::platform::fs_read_file(path, text, error)) return std::string();
  return text;
}

std::string json_escape(const std::string& text) {
  std::string out;
  for (const char ch : text) {
    if (ch == '\\' || ch == '"') out.push_back('\\');
    out.push_back(ch);
  }
  return out;
}

std::string case_root(const char* label) {
  static int counter = 0;
  ++counter;
  return gda::cli::platform::path_join(
      temp_root(), std::string("gda-cli-journal-") + label + "-" +
                       std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                       std::to_string(gda::cli::platform::clock_now_millis()) + "-" +
                       std::to_string(counter));
}

std::string events_for(const std::vector<std::string>& argv, const char* label) {
  const std::string root = case_root(label);
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  log.reset();
  if (!log.begin_at(root, argv)) return std::string();
  log.end(0);
  const std::string dir = gda::cli::platform::path_join(
      gda::cli::platform::path_join(
          gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "logs"), "cli"),
      "operations");
  const std::string events = read_file(gda::cli::platform::path_join(
      gda::cli::platform::path_join(gda::cli::platform::path_join(dir, "runs"), log.run_id()),
      "events.jsonl"));
  std::string remove_error;
  gda::cli::platform::fs_remove_tree(root, remove_error);
  log.reset();
  return events;
}

}  // namespace

TEST(CliOperationLog, WritesRunFilesWithDesensitizedArgumentsAndOutcome) {
  const std::string root = gda::cli::platform::path_join(
      temp_root(), "gda-cli-journal-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                       std::to_string(gda::cli::platform::clock_now_millis()));
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  log.reset();
  ASSERT_TRUE(log.begin_at(root, {"gda", "--project", root, "get", "--token", "super-secret"}));
  const std::string run_id = log.run_id();
  ASSERT_FALSE(run_id.empty());
  log.target_resolved(root, "inst-1", "plugin-index", true, "target ok");
  const std::string request_id = gda::cli::services::journal::make_request_id(run_id, 1);
  ASSERT_LE(request_id.size(), 128u);
  EXPECT_NE(request_id.find(run_id), std::string::npos);
  log.request_prepared(request_id, "program.run", 30000);
  log.request_outcome(request_id, "completed", true, 12, "ok");
  log.end(0);
  const std::string run_dir = gda::cli::platform::path_join(
      gda::cli::platform::path_join(
          gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "logs"), "cli"),
      "operations");
  const std::string run = gda::cli::platform::path_join(gda::cli::platform::path_join(run_dir, "runs"), run_id);
  const std::string events = read_file(gda::cli::platform::path_join(run, "events.jsonl"));
  EXPECT_EQ(events.find("super-secret"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
  EXPECT_NE(events.find("\"command\":\"get\""), std::string::npos);
  EXPECT_NE(events.find("cli.operation"), std::string::npos);
  EXPECT_NE(events.find(request_id), std::string::npos);
  EXPECT_NE(events.find("inst-1"), std::string::npos);
  EXPECT_NE(events.find("target ok"), std::string::npos);
  std::size_t cursor = 0;
  bool saw_command = false;
  bool saw_result = false;
  while (cursor < events.size()) {
    const std::size_t end = events.find('\n', cursor);
    const std::string line = events.substr(cursor, end == std::string::npos ? std::string::npos : end - cursor);
    if (line.empty()) break;
    JsonValue doc;
    std::string error;
    ASSERT_TRUE(gda::cli::model::parse_json(line, doc, error)) << error << " line: " << line;
    EXPECT_EQ(doc.find("schema_version")->as_number(), 1);
    EXPECT_EQ(doc.find("kind")->as_string(), "cli.operation");
    EXPECT_EQ(doc.find("side")->as_string(), "cli");
    EXPECT_EQ(doc.find("run_id")->as_string(), run_id);
    EXPECT_FALSE(doc.find("ts")->as_string().empty());
    EXPECT_TRUE(doc.find("data")->is_object());
    const std::string type = doc.find("type")->as_string();
    saw_command |= type == "cli.command";
    saw_result |= type == "cli.result";
    cursor = end == std::string::npos ? events.size() : end + 1;
  }
  EXPECT_TRUE(saw_command);
  EXPECT_TRUE(saw_result);
  const std::string meta = read_file(gda::cli::platform::path_join(run, "meta.json"));
  EXPECT_NE(meta.find("\"complete\":true"), std::string::npos);
  EXPECT_NE(meta.find("\"exit_code\":0"), std::string::npos);
  const std::string latest = read_file(gda::cli::platform::path_join(
      gda::cli::platform::path_join(
          gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "logs"), "cli"),
      "latest.json"));
  EXPECT_NE(latest.find(run_id), std::string::npos);
  EXPECT_NE(latest.find("\"ended\":true"), std::string::npos);
  std::string remove_error;
  gda::cli::platform::fs_remove_tree(root, remove_error);
  log.reset();
}

TEST(CliOperationLog, RedactsValueByPropertyNameAndJsonArgs) {
  const std::string root = gda::cli::platform::path_join(
      temp_root(), "gda-cli-journal-redact-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                       std::to_string(gda::cli::platform::clock_now_millis()));
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  log.reset();
  ASSERT_TRUE(log.begin_at(root, {"gda", "set", "--scene", "Level/Player", "--property", "api_token",
                                  "--value", "super-secret", "--args", "{\"password\":\"hunter2\",\"visible\":true}",
                                  "--confirm"}));
  log.end(0);
  const std::string run_dir = gda::cli::platform::path_join(
      gda::cli::platform::path_join(
          gda::cli::platform::path_join(
              gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "logs"), "cli"),
          "operations"),
      "runs");
  std::vector<std::string> runs;
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_list_directory(run_dir, runs, error));
  ASSERT_EQ(runs.size(), 1u);
  const std::string events = read_file(gda::cli::platform::path_join(
      gda::cli::platform::path_join(run_dir, runs.front()), "events.jsonl"));
  EXPECT_FALSE(events.empty());
  EXPECT_EQ(events.find("super-secret"), std::string::npos);
  EXPECT_EQ(events.find("hunter2"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
  EXPECT_NE(events.find("\"command\":\"set\""), std::string::npos);
  std::string remove_error;
  gda::cli::platform::fs_remove_tree(root, remove_error);
  log.reset();
}

TEST(CliOperationLog, LatestJsonStaysParseableAcrossRuns) {
  const std::string root = gda::cli::platform::path_join(
      temp_root(), "gda-cli-journal-latest-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                       std::to_string(gda::cli::platform::clock_now_millis()));
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  const std::string latest = gda::cli::platform::path_join(
      gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "logs"), "cli");
  for (int index = 0; index < 4; ++index) {
    log.reset();
    ASSERT_TRUE(log.begin_at(root, {"gda", "driver", "status"}));
    log.end(0);
    JsonValue doc;
    std::string error;
    ASSERT_TRUE(gda::cli::model::parse_json(
        read_file(gda::cli::platform::path_join(latest, "latest.json")), doc, error)) << error;
    EXPECT_EQ(doc.find("run_id")->as_string(), log.run_id());
  }
  std::string remove_error;
  gda::cli::platform::fs_remove_tree(root, remove_error);
  log.reset();
}

TEST(CliOperationLog, ConnectionFailureStillWritesToOwnerProject) {
  const std::string root = gda::cli::platform::path_join(
      temp_root(), "gda-cli-journal-fail-" + std::to_string(gda::cli::platform::process_current_pid()) + "-" +
                       std::to_string(gda::cli::platform::clock_now_millis()));
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  log.reset();
  ASSERT_TRUE(log.begin_at(root, {"gda", "get", "--password=hunter2"}));
  log.connection_failed("cannot connect");
  log.end(2);
  const std::string project = json_escape(root);
  const std::string dir = gda::cli::platform::path_join(
      gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "logs"), "cli");
  const std::string latest = read_file(gda::cli::platform::path_join(dir, "latest.json"));
  EXPECT_NE(latest.find(project), std::string::npos);
  std::string error;
  std::vector<std::string> runs;
  ASSERT_TRUE(gda::cli::platform::fs_list_directory(
      gda::cli::platform::path_join(gda::cli::platform::path_join(dir, "operations"), "runs"), runs, error));
  ASSERT_EQ(runs.size(), 1u);
  const std::string events = read_file(gda::cli::platform::path_join(
      gda::cli::platform::path_join(
          gda::cli::platform::path_join(gda::cli::platform::path_join(dir, "operations"), "runs"), runs.front()),
      "events.jsonl"));
  EXPECT_NE(events.find("connection.failed"), std::string::npos);
  EXPECT_EQ(events.find("hunter2"), std::string::npos);
  std::string remove_error;
  gda::cli::platform::fs_remove_tree(root, remove_error);
  log.reset();
}

TEST(CliOperationLog, RedactsValueInAnyLegalFlagOrder) {
  struct Case {
    std::vector<std::string> argv;
    const char* secret;
  };
  const std::vector<Case> cases = {
      {{"gda", "set", "--scene", ".", "--value", "SecretAlpha", "--property", "api_token", "--confirm"},
       "SecretAlpha"},
      {{"gda", "set", "--confirm", "--value", "SecretBeta", "--property=api_token"}, "SecretBeta"},
      {{"gda", "set", "--value=SecretGamma", "--property", "api_token", "--confirm"}, "SecretGamma"},
      {{"gda", "set", "--property", "name", "--value", "VisibleName", "--property", "api_token",
        "--value", "SecretDelta", "--confirm"},
       "SecretDelta"},
  };
  for (const auto& item : cases) {
    const std::string events = events_for(item.argv, "order");
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.find(item.secret), std::string::npos) << item.secret;
    EXPECT_NE(events.find("[redacted]"), std::string::npos);
    EXPECT_NE(events.find("flags"), std::string::npos);
  }
}

TEST(CliOperationLog, RedactsUnknownSensitiveOptionAndDoesNotSwallowBooleanFlags) {
  const std::string events = events_for(
      {"gda", "get", "--confirm", "--scene", ".", "--token", "SecretAfterConfirm"}, "unknown");
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.find("SecretAfterConfirm"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
  EXPECT_NE(events.find("--confirm"), std::string::npos);
  EXPECT_NE(events.find(R"cmd("command":"get")cmd"), std::string::npos);

  const std::string batch = events_for({"gda", "--batch", "get", "--token", "SecretBatch"}, "batch");
  ASSERT_FALSE(batch.empty());
  EXPECT_EQ(batch.find("SecretBatch"), std::string::npos);
  EXPECT_NE(batch.find(R"cmd("command":"get")cmd"), std::string::npos);
  EXPECT_NE(batch.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, KeepsNonSensitiveValueWhenPropertyIsKnown) {
  const std::string events = events_for(
      {"gda", "set", "--scene", ".", "--property", "position", "--value", "[1,2]", "--confirm"}, "plain");
  ASSERT_FALSE(events.empty());
  EXPECT_NE(events.find("[1,2]"), std::string::npos);
  EXPECT_EQ(events.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, RedactsNestedSensitiveJsonKeysRecursively) {
  const std::string events = events_for(
      {"gda", "call", "--scene", ".", "--method", "run", "--args",
       R"item({"items":[{"api_token":"NestedSecretOne"},{"config":{"PASSWORD":"NestedSecretTwo"}}],"visible":true,"list":[{"secret":"NestedSecretThree"}]})item",
       "--confirm"},
      "nested");
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.find("NestedSecretOne"), std::string::npos);
  EXPECT_EQ(events.find("NestedSecretTwo"), std::string::npos);
  EXPECT_EQ(events.find("NestedSecretThree"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
  EXPECT_NE(events.find("visible"), std::string::npos);

  const std::string array = events_for(
      {"gda", "call", "--scene", ".", "--method", "run", "--args", R"arr([{"token":"ArraySecret"}])arr",
       "--confirm"},
      "array");
  ASSERT_FALSE(array.empty());
  EXPECT_EQ(array.find("ArraySecret"), std::string::npos);

  const std::string value = events_for(
      {"gda", "set", "--scene", ".", "--property", "config", "--value", R"val({"api_token":"ValueSecret"})val",
       "--confirm"},
      "value");
  ASSERT_FALSE(value.empty());
  EXPECT_EQ(value.find("ValueSecret"), std::string::npos);

  const std::string invalid = events_for(
      {"gda", "call", "--scene", ".", "--method", "run", "--args", "not-json", "--confirm"}, "invalid");
  ASSERT_FALSE(invalid.empty());
  EXPECT_EQ(invalid.find("not-json"), std::string::npos);
  EXPECT_NE(invalid.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, CommandTokenSkipsComposedFlagValues) {
  const std::string events = events_for(
      {"gda", "--scene", "Level/Player", "get", "--token", "SecretAfterScene"}, "verb");
  ASSERT_FALSE(events.empty());
  EXPECT_NE(events.find(R"cmd("command":"get")cmd"), std::string::npos);
  EXPECT_EQ(events.find("SecretAfterScene"), std::string::npos);
}

TEST(CliOperationLog, CapsEventsFileDuringLongRunningCommand) {
  const std::string root = case_root("events-cap");
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  log.reset();
  ASSERT_TRUE(log.begin_at(root, {"gda", "get"}));
  const std::string run_id = log.run_id();
  const std::string events_path = gda::cli::platform::path_join(
      gda::cli::platform::path_join(
          gda::cli::platform::path_join(
              gda::cli::platform::path_join(
                  gda::cli::platform::path_join(root, ".gda"), "logs"), "cli"),
          "operations"),
      gda::cli::platform::path_join(gda::cli::platform::path_join("runs", run_id), "events.jsonl"));
  std::string filler;
  filler.reserve(3u * 1024u * 1024u);
  const std::string line = "{\"seq\":1,\"type\":\"fill\",\"message\":\"" +
                           std::string(900, 'x') + "\"}\n";
  while (filler.size() + line.size() < 3u * 1024u * 1024u) filler += line;
  std::string error;
  ASSERT_TRUE(gda::cli::platform::fs_write_file(events_path, filler, error)) << error;
  log.end(0);
  const std::string events = read_file(events_path);
  EXPECT_LE(events.size(), 2u * 1024u * 1024u + 4096u);
  EXPECT_NE(events.find("\"cli.result\""), std::string::npos);
  EXPECT_EQ(events.back(), '\n');
  const std::size_t first_break = events.find('\n');
  ASSERT_NE(first_break, std::string::npos);
  JsonValue first_row;
  std::string parse_error;
  EXPECT_TRUE(gda::cli::model::parse_json(events.substr(0, first_break), first_row, parse_error))
      << parse_error;
  gda::cli::platform::fs_remove_tree(root, error);
  log.reset();
}


TEST(CliOperationLog, TailPreservesLaterSourceCursorWhenByteBudgetExhausted) {
  using namespace gda::cli;
  const std::string root = case_root("tail-budget");
  const std::string editor_dir = platform::path_join(
      platform::path_join(root, "editor-output/segments"), "20260101T000000Z-100-editor");
  const std::string debugger_dir = platform::path_join(
      platform::path_join(root, "debugger/runs"), "20260101T000000Z-200-game");
  std::string error;
  ASSERT_TRUE(platform::fs_make_directories(editor_dir, error)) << error;
  ASSERT_TRUE(platform::fs_make_directories(debugger_dir, error)) << error;
  const std::string long_line = std::string(2200, 'x') + "\n";
  std::string editor_text;
  editor_text.reserve(1100 * long_line.size());
  for (int i = 0; i < 1100; ++i) editor_text += long_line;
  ASSERT_TRUE(platform::fs_write_file(platform::path_join(editor_dir, "output.log"), editor_text, error)) << error;
  ASSERT_TRUE(platform::fs_write_file(platform::path_join(debugger_dir, "events.jsonl"),
                                      "{\"seq\":1,\"message\":\"game boot\"}\n", error)) << error;
  app::LogCursor cursor;
  cursor.source = "debugger";
  cursor.segment = "debugger/runs/20260101T000000Z-200-game";
  cursor.offset = 10;
  std::string encoded;
  ASSERT_TRUE(app::encode_log_cursor(cursor, encoded));
  app::LogQuery query;
  query.limit = 1000;
  query.cursors["debugger"] = cursor;
  JsonValue out;
  ASSERT_TRUE(app::collect_log_tail(root, query, out, error)) << error;
  ASSERT_TRUE(out.find("truncated")->as_boolean());
  EXPECT_EQ(out.find("cursors")->find("debugger")->as_string(), encoded);
  platform::fs_remove_tree(root, error);
}

TEST(CliOperationLog, RedactsCookieAndKeepsOrdinaryWordBoundaries) {
  const std::string events = events_for(
      {"gda", "call", "--scene", ".", "--method", "run", "--args",
       R"({"session_cookie":"HideCookie","keyframe":"KeepFrame","author":"KeepAuthor","monkey":"PlainMonkeyText","keyword":"KeepKeyword"})",
       "--confirm"},
      "cookie");
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.find("HideCookie"), std::string::npos);
  EXPECT_NE(events.find("PlainMonkeyText"), std::string::npos);
  EXPECT_NE(events.find("KeepFrame"), std::string::npos);
  EXPECT_NE(events.find("KeepAuthor"), std::string::npos);
  EXPECT_NE(events.find("KeepKeyword"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, RedactsJsonArgsScalars) {
  for (const char* scalar : {"123", "true", R"("my-secret")"}) {
    const std::string events = events_for(
        {"gda", "call", "--scene", ".", "--method", "run", "--args", scalar, "--confirm"}, "scalar");
    ASSERT_FALSE(events.empty()) << scalar;
    EXPECT_EQ(events.find(scalar), std::string::npos) << scalar;
    EXPECT_NE(events.find("[redacted]"), std::string::npos) << scalar;
  }
}

TEST(CliOperationLog, LongArgvKeepsRedactionAfterTokenCap) {
  std::vector<std::string> argv = {"gda"};
  for (int i = 0; i < 50; ++i) argv.push_back("x");
  argv.insert(argv.end(), {"set", "--scene", ".", "--value", "LongLateSecret", "--confirm"});
  for (int i = 0; i < 20; ++i) argv.push_back("y");
  argv.insert(argv.end(), {"--property", "secret_field"});
  const std::string events = events_for(argv, "long-argv");
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.find("LongLateSecret"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, OptionLikeValueIsNotPairedAsFlagValue) {
  const std::string events = events_for(
      {"gda", "set", "--scene", ".", "--value", "--token", "OptionLikeSecret", "--confirm"}, "opt-like");
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.find("OptionLikeSecret"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, RemovesTempFileWhenRenameFails) {
  using namespace gda::cli::platform;
  const std::string root = case_root("temp-cleanup");
  gda::cli::services::journal::CliOperationLog& log =
      gda::cli::services::journal::CliOperationLog::instance();
  log.reset();
  ASSERT_TRUE(log.begin_at(root, {"gda", "get"}));
  const std::string run_dir = path_join(
      path_join(path_join(path_join(path_join(root, ".gda"), "logs"), "cli"), "operations"),
      path_join("runs", log.run_id()));
  const std::string events_path = path_join(run_dir, "events.jsonl");
  std::string error;
  ASSERT_TRUE(fs_remove_file(events_path, error)) << error;
  ASSERT_TRUE(fs_make_directories(events_path, error)) << error;
  log.end(0);
  std::vector<std::string> entries;
  ASSERT_TRUE(fs_list_directory(run_dir, entries, error)) << error;
  for (const auto& entry : entries) {
    EXPECT_EQ(entry.find(".tmp"), std::string::npos) << entry;
  }
  fs_remove_tree(root, error);
  log.reset();
}

TEST(CliOperationLog, LogTailRedactionUsesTokenBoundaries) {
  using namespace gda::cli;
  const std::string root = case_root("tail-tokens");
  const std::string seg = platform::path_join(
      platform::path_join(platform::path_join(root, "editor-output"), "segments"), "seg-1");
  std::string error;
  ASSERT_TRUE(platform::fs_make_directories(seg, error)) << error;
  const std::string content =
      "keyframe=\"KeepFrame\"\n"
      "author=\"KeepAuthor\"\n"
      "monkey=\"PlainMonkeyText\"\n"
      "keyword=\"KeepKeyword\"\n"
      "session_cookie=\"HideCookie\"\n"
      "api_key=\"HideKey\"\n";
  ASSERT_TRUE(platform::fs_write_file(platform::path_join(seg, "output.log"), content, error)) << error;
  app::LogQuery query;
  query.source = "editor";
  query.redact = true;
  model::JsonValue out;
  ASSERT_TRUE(app::collect_log_tail(root, query, out, error)) << error;
  const std::string rendered = out.dump_compact();
  EXPECT_NE(rendered.find("KeepFrame"), std::string::npos);
  EXPECT_NE(rendered.find("KeepAuthor"), std::string::npos);
  EXPECT_NE(rendered.find("PlainMonkeyText"), std::string::npos);
  EXPECT_NE(rendered.find("KeepKeyword"), std::string::npos);
  EXPECT_EQ(rendered.find("HideCookie"), std::string::npos);
  EXPECT_EQ(rendered.find("HideKey"), std::string::npos);
  EXPECT_NE(rendered.find("[redacted]"), std::string::npos);
  platform::fs_remove_tree(root, error);
}

TEST(CliOperationLog, LogTailRedactsNestedJsonInsideDataContainer) {
  using namespace gda::cli;
  const std::string root = case_root("tail-nested-data");
  const std::string seg = platform::path_join(
      platform::path_join(platform::path_join(root, "editor-output"), "segments"), "seg-1");
  std::string error;
  ASSERT_TRUE(platform::fs_make_directories(seg, error)) << error;
  const std::string content =
      "{\"seq\":2,\"type\":\"debugger.error\",\"message\":\"token=\\\"abc123\\\"\","
      "\"data\":{\"api_key\":\"super-secret\",\"nested\":{\"password\":\"p@ss\"}},\"token\":\"xyz\"}\n";
  ASSERT_TRUE(platform::fs_write_file(platform::path_join(seg, "output.log"), content, error)) << error;
  app::LogQuery query;
  query.source = "editor";
  query.redact = true;
  model::JsonValue out;
  ASSERT_TRUE(app::collect_log_tail(root, query, out, error)) << error;
  const model::JsonValue* lines = out.find("lines");
  ASSERT_NE(lines, nullptr);
  ASSERT_TRUE(lines->is_array() && !lines->items().empty());
  const model::JsonValue* line = lines->items().front().find("line");
  ASSERT_NE(line, nullptr);
  const std::string text = line->as_string();
  EXPECT_NE(text.find("\"api_key\":\"["), std::string::npos) << text;
  EXPECT_NE(text.find("\"password\":\"["), std::string::npos) << text;
  EXPECT_EQ(text.find("super-secret"), std::string::npos) << text;
  EXPECT_EQ(text.find("p@ss"), std::string::npos) << text;
  EXPECT_EQ(text.find("abc123"), std::string::npos) << text;
  platform::fs_remove_tree(root, error);
}

TEST(GcpRequestFrame, TraceparentFollowsW3CLength) {
  const std::string frame = gda::cli::services::gcp::build_request_frame("hello", {}, "inst-1", 1000, "id-1");
  JsonValue doc;
  std::string error;
  ASSERT_TRUE(gda::cli::model::parse_json(frame, doc, error)) << error;
  const JsonValue* trace = doc.find("trace");
  ASSERT_NE(trace, nullptr);
  const JsonValue* traceparent = trace->find("traceparent");
  ASSERT_NE(traceparent, nullptr);
  ASSERT_TRUE(traceparent->is_string());
  EXPECT_EQ(traceparent->as_string().size(), 55u);
  EXPECT_TRUE(gda::gcp::valid_traceparent(traceparent->as_string()));
}

TEST(GcpRequestFrame, ResponseRejectsNonFiniteAndOutOfRangeErrorNumbers) {
  for (const char* number : {"1e300", "-1e300", "2147483648", "-2147483649"}) {
    const std::string frame = std::string(R"({"v":1,"kind":"response","id":"r-1","status":"error","error":)") +
                              number + R"(,"error_message":"bad"})";
    gda::cli::services::gcp::Response response;
    EXPECT_FALSE(gda::cli::services::gcp::parse_response(frame, response)) << number;
  }
  gda::cli::services::gcp::Response valid;
  ASSERT_TRUE(gda::cli::services::gcp::parse_response(
      R"({"v":1,"kind":"response","id":"r-1","status":"error","error":12,"error_message":"bad"})", valid));
  EXPECT_EQ(valid.error, 12);
}

TEST(GcpRequestFrame, OptionalClientFieldsAreEmitted) {
  const std::string frame = gda::cli::services::gcp::build_request_frame(
      "program.run", {}, "inst-1", 5000, "id-1", "run-1", "owner-project");
  JsonValue doc;
  std::string error;
  ASSERT_TRUE(gda::cli::model::parse_json(frame, doc, error)) << error;
  const JsonValue* client = doc.find("client");
  ASSERT_NE(client, nullptr);
  ASSERT_NE(client->find("run_id"), nullptr);
  EXPECT_EQ(client->find("run_id")->as_string(), "run-1");
  ASSERT_NE(client->find("project"), nullptr);
  EXPECT_EQ(client->find("project")->as_string(), "owner-project");
  const std::string legacy = gda::cli::services::gcp::build_request_frame("hello", {}, "inst-1", 1000, "id-2");
  JsonValue legacy_doc;
  ASSERT_TRUE(gda::cli::model::parse_json(legacy, legacy_doc, error));
  EXPECT_EQ(legacy_doc.find("client"), nullptr);
}
TEST(GcpEnvelopeClient, EnvelopeCarriesClientIdentity) {
  gda::gcp::GcpEnvelope envelope;
  envelope.client_run_id = "run-42";
  envelope.client_project = "owner-project";
  EXPECT_EQ(envelope.client_run_id, "run-42");
  EXPECT_EQ(envelope.client_project, "owner-project");
  gda::gcp::GcpEnvelope legacy;
  EXPECT_TRUE(legacy.client_run_id.empty());
  EXPECT_TRUE(legacy.client_project.empty());

}

TEST(CliOperationLog, SanitizeLogTextBudgetsEscapedControls) {
  using gda::cli::services::journal::sanitize_log_text;
  EXPECT_EQ(sanitize_log_text(std::string(3, '\x01'), 20), "\\u0001\\u0001\\u0001");
  EXPECT_EQ(sanitize_log_text(std::string(4, '\x01'), 20), "\\u0001\\u0001\\u0001..");
  EXPECT_EQ(sanitize_log_text(std::string(30, 'a'), 10), "aaaaaaaa..");
}

TEST(CliOperationLog, RedactsUppercaseValueAndArgsFlags) {
  const std::string events = events_for(
      {"gda", "--VALUE={\"api_secret\":\"UpperValueSecret\"}", "--ARGS={\"password\":\"UpperArgsSecret\"}"},
      "upper-flags");
  EXPECT_EQ(events.find("UpperValueSecret"), std::string::npos);
  EXPECT_EQ(events.find("UpperArgsSecret"), std::string::npos);
  EXPECT_NE(events.find("[redacted]"), std::string::npos);
}

TEST(CliOperationLog, RunIdAndRotationGuardEntropyAndDiskAccounting) {
  using namespace gda::cli;
  const std::string self(__FILE__);
  const std::string root = platform::path_parent(platform::path_parent(platform::path_parent(self)));
  const std::string source_path = platform::path_join(platform::path_join(root, "src"),
      platform::path_join(platform::path_join("cli", "services"),
          platform::path_join("journal", "cli_operation_log.cpp")));
  std::string source;
  std::string error;
  ASSERT_TRUE(platform::fs_read_file(source_path, source, error)) << error;
  EXPECT_NE(source.find("if (random.empty()) return std::string();"), std::string::npos);
  EXPECT_NE(source.find("for (const std::string& file : files)"), std::string::npos);
  EXPECT_NE(source.find("if (!platform::fs_read_file(full, content, error))"), std::string::npos);
  EXPECT_NE(source.find("if (!platform::fs_list_directory(dir, files, error))"), std::string::npos);
  const std::string run_id = services::journal::make_cli_run_id();
  ASSERT_GT(run_id.size(), 20u);
  EXPECT_EQ(run_id.find("run-"), 0u);
  const std::string suffix = run_id.substr(run_id.size() - 16);
  EXPECT_EQ(suffix.find_first_not_of("0123456789abcdef"), std::string::npos);
  const std::size_t first_sep = run_id.find('-', 4);
  ASSERT_NE(first_sep, std::string::npos);
  const std::string timestamp = run_id.substr(4, first_sep - 4);
  EXPECT_EQ(timestamp.size(), 13u);
  EXPECT_EQ(timestamp.find_first_not_of("0123456789"), std::string::npos);
  std::string next_id;
  for (int attempt = 0; attempt < 2000; ++attempt) {
    next_id = services::journal::make_cli_run_id();
    if (next_id.substr(4, 13) != timestamp) break;
  }
  EXPECT_NE(next_id.substr(4, 13), timestamp);
  EXPECT_LT(run_id, next_id);
  const std::string case_dir = case_root("rotation");
  services::journal::CliOperationLog& log = services::journal::CliOperationLog::instance();
  log.reset();
  ASSERT_TRUE(log.begin_at(case_dir, {"gda"}));
  const std::string runs = platform::path_join(
      platform::path_join(platform::path_join(platform::path_join(case_dir, ".gda"), "logs"), "cli"),
      platform::path_join("operations", "runs"));
  for (int index = 0; index < 25; ++index) {
    const std::string dir = platform::path_join(runs, "run-old-" + std::to_string(index));
    ASSERT_TRUE(platform::fs_make_directories(dir, error)) << error;
    ASSERT_TRUE(platform::fs_write_file(platform::path_join(dir, "events.jsonl"), "{}", error)) << error;
    ASSERT_TRUE(platform::fs_write_file(platform::path_join(dir, "meta.json"), "{}", error)) << error;
    ASSERT_TRUE(platform::fs_write_file(platform::path_join(dir, "leftover.tmp"), "x", error)) << error;
  }
  log.reset();
  ASSERT_TRUE(log.begin_at(case_dir, {"gda"}));
  std::vector<std::string> entries;
  ASSERT_TRUE(platform::fs_list_directory(runs, entries, error)) << error;
  EXPECT_LE(entries.size(), 24u);
  EXPECT_TRUE(platform::fs_exists(platform::path_join(platform::path_join(runs, log.run_id()), "events.jsonl")));
  log.end(0);
  log.reset();
  ASSERT_TRUE(platform::fs_remove_tree(case_dir, error)) << error;
}
std::string test_project_root(const char* label) {
  const std::string root = case_root(label);
  std::string error;
  if (!gda::cli::platform::fs_make_directories(
          gda::cli::platform::path_join(gda::cli::platform::path_join(root, ".gda"), "testkit"), error))
    return std::string();
  if (!gda::cli::platform::fs_make_directories(gda::cli::platform::path_join(root, "test"), error))
    return std::string();
  if (!gda::cli::platform::fs_make_directories(
          gda::cli::platform::path_join(root, "addons/game-develop-autopilot/testkit"), error))
    return std::string();
  gda::cli::platform::fs_write_file(gda::cli::platform::path_join(root, "project.godot"),
                                    "config_version=5\n", error);
  gda::cli::platform::fs_write_file(
      gda::cli::platform::path_join(root, "addons/game-develop-autopilot/testkit/runner.tscn"),
      "[gd_scene format=3]\n", error);
  gda::cli::platform::fs_write_file(
      gda::cli::platform::path_join(root, "test/sample_test.gd"),
      "extends \"res://addons/game-develop-autopilot/testkit/gda_test_case.gd\"\n"
      "# gda: tags=smoke layer=unit\nfunc test_one() -> void:\n    assertions.eq(1, 1)\n", error);
  return root;
}

TEST(TestCommand, InventoryRejectsNonNumericLayerMinCases) {
  using namespace gda::cli;
  const std::string root = test_project_root("inventory-type");
  ASSERT_FALSE(root.empty());
  std::string error;
  ASSERT_TRUE(platform::fs_write_file(
      gda::cli::platform::path_join(platform::path_join(root, ".gda/testkit"), "inventory_baseline.json"),
      "{\"layer_min_cases\":{\"unit\":\"3\"}}", error)) << error;
  app::CommandContext context;
  context.cwd = root;
  EXPECT_EQ(app::test_command(context, {"test", "inventory-check", "--project", root}), 1);
  platform::fs_remove_tree(root, error);
}

TEST(TestCommand, DiscoverFailsWhenManifestCannotBeWritten) {
  using namespace gda::cli;
  const std::string root = test_project_root("discover-write");
  ASSERT_FALSE(root.empty());
  std::string error;
  const std::string manifest = platform::path_join(platform::path_join(root, ".gda/testkit"), "manifest.json");
  ASSERT_TRUE(platform::fs_make_directories(manifest, error)) << error;
  app::CommandContext context;
  context.cwd = root;
  EXPECT_EQ(app::test_command(context, {"test", "discover", "--project", root}), 2);
  platform::fs_remove_tree(root, error);
}

TEST(TestCommand, RejectsTrailingGarbageInIntegerOptions) {
  using namespace gda::cli;
  app::CommandContext context;
  EXPECT_EQ(app::test_command(context, {"test", "discover", "--shards", "12abc", "--help"}), 3);
  EXPECT_EQ(app::test_command(context, {"test", "discover", "--shards=1x", "--help"}), 3);
}

TEST(TestCommand, ValidatesGlobalFormatOption) {
  using namespace gda::cli;
  spec::OptionsView options;
  spec::OptionValue format;
  format.name = "format";
  format.type = spec::FlagType::kString;
  format.text = "bogus";
  options.add_keyed("formatText", format);
  app::CommandContext context;
  context.options = &options;
  EXPECT_EQ(app::test_command(context, {"test", "discover", "--help"}), 3);
}

TEST(TestCommand, RejectsOutOfRangeShardIndex) {
  using namespace gda::cli;
  const std::string root = test_project_root("shard-range");
  ASSERT_FALSE(root.empty());
  std::string executable;
  ASSERT_TRUE(platform::process_executable_path(executable));
  app::CommandContext context;
  context.cwd = root;
  EXPECT_EQ(app::test_command(context, {"test", "run", "--project", root, "--godot", executable,
                                        "--shards", "2", "--shard", "5"}), 3);
  std::string error;
  platform::fs_remove_tree(root, error);
}


TEST(TestCommand, DiscoverBoundsRecursiveDirectoryDepth) {
  using namespace gda::cli;
  const std::string root = test_project_root("dep");
  ASSERT_FALSE(root.empty());
  std::string deep = platform::path_join(root, "test");
  std::string error;
  for (int i = 0; i < 30; ++i) {
    deep = platform::path_join(deep, "d");
    ASSERT_TRUE(platform::fs_make_directories(deep, error)) << error;
  }
  ASSERT_TRUE(platform::fs_write_file(
      platform::path_join(deep, "a.gd"),
      "extends \"res://addons/game-develop-autopilot/testkit/gda_test_case.gd\"\n"
      "# gda: tags=smoke layer=unit\nfunc test_deep() -> void:\n    assertions.eq(1, 1)\n", error)) << error;
  ASSERT_TRUE(platform::fs_write_file(
      platform::path_join(platform::path_join(root, ".gda/testkit"), "inventory_baseline.json"),
      "{\"min_cases\":2}", error)) << error;
  app::CommandContext context;
  context.cwd = root;
  EXPECT_EQ(app::test_command(context, {"test", "inventory-check", "--project", root}), 1);
  platform::fs_remove_tree(root, error);
}

TEST(TestCommand, ExportCheckRequiresLoadPackSuccess) {
  using namespace gda::cli;
  const std::string root = test_project_root("export-load-pack");
  ASSERT_FALSE(root.empty());
  std::string error;
  ASSERT_TRUE(platform::fs_write_file(
      platform::path_join(root, "export_presets.cfg"),
      "[preset.0]\nname=\"Linux\"\nexclude_filter=\"res://test/*,res://addons/game-develop-autopilot/testkit/*\"\n",
      error)) << error;
  std::string executable;
  ASSERT_TRUE(platform::process_executable_path(executable));
  const std::string helper = platform::path_join(platform::path_parent(executable),
      std::string("gda_cli_process_helper") + (platform::path_separator() == '\\' ? ".exe" : ""));
  app::CommandContext context;
  context.cwd = root;
  EXPECT_EQ(app::test_command(context, {"test", "export-check", "--confirm", "--project", root,
                                        "--godot", helper}), 1);
  platform::fs_remove_tree(root, error);
}

