#include "core/command_queue.hpp"
#include "runtime/runtime_ops.hpp"
#include "runtime/capture_retention.hpp"
#include "runtime/debugger_ops.hpp"

#include <atomic>
#include <deque>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <string>

#include "core/observability/editor_output_log.hpp"
#include "core/observability/operation_log.hpp"
#include "support/test_temp.hpp"

using game_develop_autopilot::CommandQueue;
using game_develop_autopilot::runtime_ops::discard_pending;
using game_develop_autopilot::runtime_ops::has_editor_queue;
using game_develop_autopilot::runtime_ops::LateResult;
using game_develop_autopilot::runtime_ops::late_result_summary;
using game_develop_autopilot::runtime_ops::needs_error_break_suppression;
using game_develop_autopilot::runtime_ops::push_late_result;
using game_develop_autopilot::runtime_ops::set_editor_queue;

TEST(RuntimeOpsTest, EditorQueueInjectionRoundTrip) {
    CommandQueue q;
    EXPECT_FALSE(has_editor_queue());
    set_editor_queue(&q);
    EXPECT_TRUE(has_editor_queue());
    set_editor_queue(nullptr);
    EXPECT_FALSE(has_editor_queue());
    set_editor_queue(nullptr);
}

TEST(RuntimeOpsTest, DiscardMissingPendingReturnsFalse) {
    std::string detail;
    EXPECT_FALSE(discard_pending(123, detail));
    EXPECT_FALSE(detail.empty());
}

TEST(RuntimeOpsTest, NeedsErrorBreakSuppressionOnlyForEvalScript) {
    EXPECT_TRUE(needs_error_break_suppression("eval", "script"));
    EXPECT_FALSE(needs_error_break_suppression("eval", "get_property"));
    EXPECT_FALSE(needs_error_break_suppression("eval", "set_property"));
    EXPECT_FALSE(needs_error_break_suppression("eval", "call_method"));
    EXPECT_FALSE(needs_error_break_suppression("status", "script"));
    EXPECT_FALSE(needs_error_break_suppression("input", "script"));
    EXPECT_FALSE(needs_error_break_suppression("", "script"));
    EXPECT_FALSE(needs_error_break_suppression("eval", ""));
    EXPECT_FALSE(needs_error_break_suppression("eval", "unknown"));
}

TEST(RuntimeOpsTest, LateResultBufferKeepsNewestFiveInOrder) {
    std::deque<LateResult> buffer;
    for (int64_t i = 1; i <= 6; ++i) {
        LateResult entry;
        entry.request_id = i;
        entry.op = "status";
        entry.age_ms = i * 10;
        entry.summary = "summary-" + std::to_string(i);
        push_late_result(buffer, entry, 5u);
    }
    ASSERT_EQ(buffer.size(), 5u);
    EXPECT_EQ(buffer.front().request_id, 2);
    EXPECT_EQ(buffer.back().request_id, 6);
    for (size_t i = 0; i < buffer.size(); ++i) {
        EXPECT_EQ(buffer[i].request_id, static_cast<int64_t>(i + 2));
        EXPECT_EQ(buffer[i].op, "status");
        EXPECT_EQ(buffer[i].age_ms, static_cast<int64_t>(i + 2) * 10);
        EXPECT_EQ(buffer[i].summary, "summary-" + std::to_string(i + 2));
    }
}

TEST(RuntimeOpsTest, LateResultBufferAppendsFifoAndIgnoresZeroCap) {
    std::deque<LateResult> buffer;
    LateResult first;
    first.request_id = 1;
    first.op = "eval";
    first.age_ms = 10;
    first.summary = "a";
    push_late_result(buffer, first, 5u);
    LateResult second;
    second.request_id = 2;
    second.op = "input";
    second.age_ms = 20;
    second.summary = "b";
    push_late_result(buffer, second, 5u);
    ASSERT_EQ(buffer.size(), 2u);
    EXPECT_EQ(buffer.front().request_id, 1);
    EXPECT_EQ(buffer.front().op, "eval");
    EXPECT_EQ(buffer.front().age_ms, 10);
    EXPECT_EQ(buffer.back().request_id, 2);
    EXPECT_EQ(buffer.back().op, "input");
    EXPECT_EQ(buffer.back().age_ms, 20);
    push_late_result(buffer, first, 0u);
    EXPECT_EQ(buffer.size(), 2u);
}

TEST(RuntimeOpsTest, LateResultSummaryPrefersErrorText) {
    game_develop_autopilot::util::JsonValue both = game_develop_autopilot::util::JsonValue::Parse(
        "{\"error\":\"boom\",\"result\":{\"x\":1}}");
    EXPECT_EQ(late_result_summary(both), "\"boom\"");

    game_develop_autopilot::util::JsonValue only_result = game_develop_autopilot::util::JsonValue::Parse("{\"result\":{\"x\":1}}");
    EXPECT_EQ(late_result_summary(only_result), "{\"x\":1}");

    game_develop_autopilot::util::JsonValue neither = game_develop_autopilot::util::JsonValue::Parse("{\"other\":1}");
    EXPECT_TRUE(late_result_summary(neither).empty());
}
TEST(RuntimeOpsTest, PollResponseFailureIncludesRequestId) {
    using Json = game_develop_autopilot::util::JsonValue;
    const Json missing = game_develop_autopilot::runtime_ops::poll_response(987654321);
    EXPECT_FALSE(missing.At("ok").GetBool());
    EXPECT_TRUE(missing.Contains("error"));
    ASSERT_TRUE(missing.Contains("request_id"));
    EXPECT_EQ(987654321, missing.At("request_id").GetInt());
}

TEST(RuntimeOpsTest, LateResultSummaryTruncatesAtTwoHundredChars) {
    const std::string exact_payload(198, 'a');
    game_develop_autopilot::util::JsonValue exact =
        game_develop_autopilot::util::JsonValue::Parse("{\"error\":\"" + exact_payload + "\"}");
    EXPECT_EQ(late_result_summary(exact), "\"" + exact_payload + "\"");
    EXPECT_EQ(late_result_summary(exact).size(), 200u);

    const std::string over_payload(200, 'b');
    game_develop_autopilot::util::JsonValue over =
        game_develop_autopilot::util::JsonValue::Parse("{\"error\":\"" + over_payload + "\"}");
    EXPECT_EQ(late_result_summary(over).size(), 200u);
    EXPECT_EQ(late_result_summary(over), "\"" + over_payload.substr(0, 199));

    const std::string long_result(300, 'c');
    game_develop_autopilot::util::JsonValue long_result_json =
        game_develop_autopilot::util::JsonValue::Parse("{\"result\":\"" + long_result + "\"}");
    EXPECT_EQ(late_result_summary(long_result_json).size(), 200u);
    EXPECT_EQ(late_result_summary(long_result_json),
              "\"" + long_result.substr(0, 199));
}

TEST(CaptureRetentionTest, RejectsTraversalAndAllowsOnlyStrictSubpaths) {
    using game_develop_autopilot::capture_retention::prune_allowed;
    const std::string root = "C:/proj/.gda/captures";
    EXPECT_TRUE(prune_allowed(root, root));
    EXPECT_TRUE(prune_allowed(root + "/sub", root));
    EXPECT_TRUE(prune_allowed(root + "\\sub\\nested", root));
    EXPECT_FALSE(prune_allowed(root + "/..", root));
    EXPECT_FALSE(prune_allowed(root + "/sub/../outside", root));
    EXPECT_FALSE(prune_allowed(root + "//..", root));
    EXPECT_FALSE(prune_allowed(root + "2", root));
    EXPECT_FALSE(prune_allowed("", root));
}

TEST(DebuggerCaptureTest, NewErrorTextTracksMonotonicWatermarkPastRingCapacity) {
    using namespace game_develop_autopilot::debugger_ops;
    for (size_t i = 0; i < 2000; ++i) {
        capture_add_log_entry("warmup", false);
    }
    const size_t before = capture_log_count();
    for (size_t i = 0; i < 2100; ++i) {
        capture_add_log_entry("filler", false);
    }
    capture_add_log_entry("LATE_COMPILE_ERROR_MARKER", true);
    EXPECT_GT(capture_log_count(), before);
    EXPECT_NE(capture_new_error_text(before).find("LATE_COMPILE_ERROR_MARKER"),
              std::string::npos);
}
namespace game_develop_autopilot::debugger_ops {
int64_t normalize_debugger_limit(const util::JsonValue *value, int64_t default_limit);
}

TEST(DebuggerOpsPaginationTest, ZeroLimitKeepsSinceIndexCursor) {
    using namespace game_develop_autopilot;
    using namespace game_develop_autopilot::debugger_ops;
    using Json = util::JsonValue;
    OperationLog::instance().shutdown();
    static std::atomic<int> counter{0};
    const auto root = gda_test::test_temp_root() / ("f5p" + std::to_string(++counter));
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    ASSERT_TRUE(OperationLog::instance().initialize(root.string()));
    for (int i = 0; i < 5; ++i) {
        OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation, "msg" + std::to_string(i));
    }
    const Json zero = handle_plugin_log_get(Json::Object{{"since_index", 0}, {"limit", 0}});
    ASSERT_FALSE(zero.Contains("error"));
    const Json &zero_result = zero.At("result");
    EXPECT_EQ(0, zero_result.At("count").GetInt());
    EXPECT_EQ(0, zero_result.At("next_index").GetInt());
    const Json next = handle_plugin_log_get(Json::Object{{"since_index", zero_result.At("next_index").GetInt()}, {"limit", 2}});
    EXPECT_EQ(2, next.At("result").At("count").GetInt());
    OperationLog::instance().shutdown();
    std::filesystem::remove_all(root, ec);
}

TEST(DebuggerOpsLimitTest, NegativeAndOversizedLimitsAreClamped) {
    using namespace game_develop_autopilot;
    using Json = util::JsonValue;
    const Json negative(-1);
    const Json minimum(std::numeric_limits<int64_t>::min());
    const Json normal(20);
    const Json maximum(std::numeric_limits<int64_t>::max());
    const Json invalid("bad");
    EXPECT_EQ(20, debugger_ops::normalize_debugger_limit(nullptr, 20));
    EXPECT_EQ(0, debugger_ops::normalize_debugger_limit(&negative, 20));
    EXPECT_EQ(0, debugger_ops::normalize_debugger_limit(&minimum, 50));
    EXPECT_EQ(20, debugger_ops::normalize_debugger_limit(&normal, 50));
    EXPECT_LE(debugger_ops::normalize_debugger_limit(&maximum, 50), 1024);
    EXPECT_EQ(50, debugger_ops::normalize_debugger_limit(&invalid, 50));
}

TEST(DebuggerOpsOutputLogTest, ZeroAndHugeLimitsStayBoundedAndWatermarkUsesReturnedTail) {
    using namespace game_develop_autopilot;
    using namespace game_develop_autopilot::debugger_ops;
    using Json = util::JsonValue;
    auto &out = EditorOutputLog::instance();
    out.shutdown();
    static std::atomic<int> counter{0};
    const auto root = gda_test::test_temp_root() / ("f5e" + std::to_string(++counter));
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    ASSERT_TRUE(out.initialize(root.string()));
    const std::string filler(90, 'x');
    for (int i = 0; i < 50000; ++i) {
        if (i == 0) out.append("F5_HEAD_MARKER " + filler, false);
        else if (i == 49999) out.append("ERROR: f5 tail error " + filler, false);
        else out.append(std::to_string(i) + " " + filler, false);
    }
    const Json zero = handle_output_get_log(Json::Object{{"limit", 0}});
    EXPECT_TRUE(zero.At("result").GetString().empty());
    EXPECT_EQ(0, zero.At("error_count").GetInt());
    EXPECT_EQ("clean", zero.At("watermark").GetString());
    const Json huge = handle_output_get_log(Json::Object{{"limit", int64_t{1} << 52}});
    const std::string tail = huge.At("result").GetString();
    EXPECT_LE(tail.size(), 4u * 1024u * 1024u + 4096u);
    EXPECT_EQ(std::string::npos, tail.find("F5_HEAD_MARKER"));
    EXPECT_NE(std::string::npos, tail.find("ERROR: f5 tail error"));
    EXPECT_EQ("errors_present", huge.At("watermark").GetString());
    EXPECT_EQ(1, huge.At("error_count").GetInt());
    out.shutdown();
    std::filesystem::remove_all(root, ec);
}