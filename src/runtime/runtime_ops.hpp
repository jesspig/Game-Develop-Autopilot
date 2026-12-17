#ifndef GDA_RUNTIME_OPS_HPP
#define GDA_RUNTIME_OPS_HPP

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include "util/json_value.hpp"
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace game_develop_autopilot {

class CommandQueue;

namespace runtime_ops {

struct LateResult {
  int64_t request_id = 0;
  int64_t sort_key = 0;
  std::string op;
  int64_t age_ms = 0;
  std::string summary;
};

std::string late_result_summary(const game_develop_autopilot::util::JsonValue &response);

void push_late_result(std::deque<LateResult> &buffer, LateResult entry,
                       size_t cap);

struct GameTimeoutReceiptInput {
  std::string op;
  int64_t request_id = 0;
  int64_t timeout_ms = 0;
  int32_t session_count = 0;
  bool awaiting_ready = false;
  int64_t responses_received = 0;
  int64_t pending_count = 0;
  int64_t last_channel_response_age_ms = -1;
  bool late_response_for_request = false;
  bool game_error_during_wait = false;
  game_develop_autopilot::util::JsonValue late_results;
};

game_develop_autopilot::util::JsonValue build_game_timeout_receipt(const GameTimeoutReceiptInput &input);

void set_editor_queue(game_develop_autopilot::CommandQueue *q);
bool has_editor_queue();
bool on_editor_main_thread();

util::JsonValue poll_response(int64_t request_id);
void process_pending();

game_develop_autopilot::util::JsonValue handle_gda_send(const std::string &op,
                                const game_develop_autopilot::util::JsonValue &params,
                                int64_t timeout_ms,
                                bool suppress_error_breaks = false,
                                bool wait_ready = true,
                                std::optional<int32_t> session_id = std::nullopt);

bool needs_error_break_suppression(const std::string &op,
                                    const std::string &action);

void suppress_error_breaks_for_eval();

void restore_error_breaks();

void run_channel_self_check(int32_t session_id);

void on_session_ready(int32_t session_id);

game_develop_autopilot::util::JsonValue wait_pending_response(int64_t request_id, int64_t timeout_ms);

bool wait_pending_completion(int64_t request_id, int64_t timeout_ms);

bool discard_pending(int64_t request_id, std::string &out_detail);

game_develop_autopilot::util::JsonValue finalize_capture_response(
    const game_develop_autopilot::util::JsonValue &pending_result,
    const game_develop_autopilot::util::JsonValue &options = game_develop_autopilot::util::JsonValue());

void handle_game_response(const std::string &json_str, int32_t session_id);

int64_t request_sort_key(int64_t request_id);

size_t late_results_count();

}

namespace composition {
util::JsonValue runtime(const util::JsonValue &step);
}
}

#endif
