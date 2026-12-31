#include "runtime/runtime_ops.hpp"
#include "runtime/game_response_match.hpp"
#include "runtime/runtime_cancellation.hpp"
#include "composition/godot_internal.hpp"
#include "runtime/debugger_ops.hpp"
#include "runtime/capture_retention.hpp"
#include "core/storage/storage_paths.hpp"
#include "util/input_guards.hpp"
#include <godot_cpp/classes/os.hpp>
#include "util/project_path.hpp"
#include "core/export_guard.hpp"
#include <charconv>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>

#include "core/command_queue.hpp"
#include "core/config.hpp"
#include "core/observability/operation_log.hpp"
#include "runtime/game_response_envelope.hpp"
#include "runtime/gda_protocol.hpp"
#include "runtime/ready_policy.hpp"

#include "runtime/debugger_access.hpp"
#include "util/error_util.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <godot_cpp/classes/editor_debugger_plugin.hpp>
#include <godot_cpp/classes/editor_debugger_session.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace game_develop_autopilot {
namespace runtime_ops {

using game_develop_autopilot::runtime::response_envelope::carry_transport_fields;
using game_develop_autopilot::util::error_json;
using JV = game_develop_autopilot::util::JsonValue;

namespace {

CommandQueue *g_editor_queue = nullptr;
std::mutex g_editor_queue_mtx;

constexpr int64_t RESPONSE_GRACE_MS = GDA_RESPONSE_GRACE_MS;
constexpr int64_t PHYSICS_STALL_DETECT_MS = 1000;
constexpr size_t RECENT_REQUEST_MAX = 64;

int64_t g_last_status_physics_frame = -1;
std::chrono::steady_clock::time_point g_last_status_time;
bool g_last_status_time_valid = false;

int64_t steady_now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

std::atomic<int64_t> g_request_sort_key{0};
std::mutex g_request_id_mtx;
std::unordered_map<int64_t, int64_t> g_request_sort_keys;

std::mt19937_64 &request_id_engine() {
  static std::mt19937_64 engine(std::random_device{}());
  return engine;
}

int64_t make_request_id() {
  std::lock_guard<std::mutex> lock(g_request_id_mtx);
  int64_t id = 0;
  do {
    id = static_cast<int64_t>(request_id_engine()() &
                              static_cast<uint64_t>(INT64_MAX));
  } while (id == 0 || g_request_sort_keys.count(id) != 0);
  g_request_sort_keys[id] = g_request_sort_key.fetch_add(1) + 1;
  return id;
}

int64_t request_sort_key_internal(int64_t request_id) {
  std::lock_guard<std::mutex> lock(g_request_id_mtx);
  const auto found = g_request_sort_keys.find(request_id);
  return found == g_request_sort_keys.end() ? 0 : found->second;
}

std::atomic<int64_t> g_last_response_steady_ms{-1};

struct PendingRequest {
  enum class State { Waiting, Completed, Cancelled };

  std::mutex mtx;
  std::condition_variable cv;
  State state = State::Waiting;
  JV response;
  std::string op;
  std::string payload;
  std::optional<int32_t> requested_session_id;
  int32_t session_id = -1;
  int32_t session_count = 0;
  bool suppress_error_breaks = false;
  bool error_breaks_suppressed = false;
  bool awaiting_ready = false;
  int64_t responses_received = 0;
  int64_t error_responses_at_dispatch = 0;
  int64_t deadline_ms = 0;
  int64_t timeout_ms = 0;
  bool self_check = false;
  JV capture_options;
};

constexpr size_t kMaxPending = 256;
constexpr int64_t kResultRetentionMs = 60000;
std::mutex g_pending_mtx;
std::map<int64_t, std::shared_ptr<PendingRequest>> g_pending;

struct SentRequestRecord {
  int64_t request_id = 0;
  std::string op;
  int64_t sent_ms = 0;
};

std::mutex g_recent_requests_mtx;
std::deque<SentRequestRecord> g_recent_requests;

std::mutex g_late_results_mtx;
std::deque<LateResult> g_late_results;

size_t late_results_count_internal() {
  std::lock_guard<std::mutex> lock(g_late_results_mtx);
  return g_late_results.size();
}
std::atomic<int64_t> g_game_error_responses{0};

void record_sent_request(int64_t request_id, const std::string &op) {
  SentRequestRecord record;
  record.request_id = request_id;
  record.op = op;
  record.sent_ms = steady_now_ms();
  std::lock_guard<std::mutex> lock(g_recent_requests_mtx);
  g_recent_requests.push_back(std::move(record));
  while (g_recent_requests.size() > RECENT_REQUEST_MAX)
    g_recent_requests.pop_front();
}

void record_late_result(int64_t request_id, const JV &parsed) {
  LateResult entry;
  entry.request_id = request_id;
  entry.summary = late_result_summary(parsed);
  {
    std::lock_guard<std::mutex> lock(g_recent_requests_mtx);
    for (auto it = g_recent_requests.rbegin(); it != g_recent_requests.rend();
         ++it) {
      if (it->request_id == request_id) {
        entry.op = it->op;
        entry.age_ms = steady_now_ms() - it->sent_ms;
        break;
      }
    }
  }
  std::lock_guard<std::mutex> lock(g_late_results_mtx);
  push_late_result(g_late_results, std::move(entry),
                   GDA_LATE_RESULT_BUFFER_MAX);
}

JV late_results_snapshot() {
  std::lock_guard<std::mutex> lock(g_late_results_mtx);
  JV arr(JV::array_tag);
  for (const LateResult &entry : g_late_results) {
    JV item(JV::object_tag);
    item["request_id"] = JV(entry.request_id);
    item["op"] = JV(entry.op);
    item["age_ms"] = JV(entry.age_ms);
    item["summary"] = JV(entry.summary);
    arr.PushBack(std::move(item));
  }
  return arr;
}

constexpr const char *ENGINE_CMD_IGNORE_ERROR_BREAKS =
    "set_ignore_error_breaks";

std::mutex g_error_break_mtx;
int g_error_break_suppression_owners = 0;
bool g_error_break_ignore_active = false;

bool broadcast_error_break_ignore(bool ignore) {
  if (!debugger_ops::DebugCapturePlugin::get_instance()) return false;
  godot::Array data;
  data.push_back(ignore);
  return debugger_broadcast_engine_command(
      godot::String(ENGINE_CMD_IGNORE_ERROR_BREAKS), data);
}

void send_error_break_restore() {
  if (broadcast_error_break_ignore(false)) {
    OperationLog::instance().log(LogSeverity::Info, OperationCategory::Transport,
                              "ignore-error-breaks restored after game eval "
                              "script");
    return;
  }
  OperationLog::instance().log(
      LogSeverity::Warning, OperationCategory::Transport,
      "ignore-error-breaks could not be restored: no active game debug "
      "session — error breaks may stay disabled in the game until it "
      "restarts");
}

void erase_pending(int64_t request_id,
                   const std::shared_ptr<PendingRequest> &pending) {
  std::lock_guard<std::mutex> lock(g_pending_mtx);
  const auto it = g_pending.find(request_id);
  if (it != g_pending.end() && it->second == pending) {
    g_pending.erase(it);
    std::lock_guard<std::mutex> ids(g_request_id_mtx);
    g_request_sort_keys.erase(request_id);
  }
}

std::shared_ptr<PendingRequest> create_pending_request(
    int64_t request_id, const std::string &op,
    std::optional<int32_t> requested_session_id) {
  auto pending = std::make_shared<PendingRequest>();
  pending->op = op;
  pending->requested_session_id = requested_session_id;
  pending->error_responses_at_dispatch = g_game_error_responses.load();
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    g_pending[request_id] = pending;
  }
  return pending;
}

bool is_eval_op(const std::string &op) {
  return op == std::string(GDA_OP_EVAL) || op == std::string(GDA_OP_EVAL_ASSERT);
}

const char *eval_timeout_cause_name(bool late_response_for_request,
                                    bool game_error_during_wait,
                                    bool channel_response_seen) {
  if (late_response_for_request || game_error_during_wait)
    return "script_error";
  if (!channel_response_seen)
    return "channel_lost";
  return "unknown";
}

bool late_results_contain(int64_t request_id) {
  std::lock_guard<std::mutex> lock(g_late_results_mtx);
  for (const LateResult &entry : g_late_results) {
    if (entry.request_id == request_id)
      return true;
  }
  return false;
}

CommandQueue *current_editor_queue() {
  std::lock_guard<std::mutex> lock(g_editor_queue_mtx);
  return g_editor_queue;
}

void cancel_all_pending(const std::string &reason) {
  int released_suppressions = 0;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    for (auto &entry : g_pending) {
      const auto &pending = entry.second;
      std::lock_guard<std::mutex> pending_lock(pending->mtx);
      if (pending->state != PendingRequest::State::Waiting)
        continue;
      pending->state = PendingRequest::State::Cancelled;
      pending->response = error_json(reason);
      if (pending->error_breaks_suppressed) {
        pending->error_breaks_suppressed = false;
        ++released_suppressions;
      }
      pending->cv.notify_all();
    }
    g_pending.clear();
    runtime_ops_detail::CancellationOrderState order;
    runtime_ops_detail::finish_cancellation_under_lock(
        order, released_suppressions, []() { restore_error_breaks(); });
  }
}

JV session_selection_error(const std::string &code, const std::string &message,
                           const std::vector<int32_t> &session_ids) {
  JV error = error_json(message);
  error["code"] = JV(code);
  error["retryable"] = JV(false);
  JV ids(JV::array_tag);
  for (int32_t session_id : session_ids) {
    ids.PushBack(JV(static_cast<int64_t>(session_id)));
  }
  error["session_ids"] = std::move(ids);
  return error;
}

JV fail_pending_request(int64_t request_id,
                        const std::shared_ptr<PendingRequest> &pending,
                        JV error) {
  bool release_error_breaks = false;
  {
    std::lock_guard<std::mutex> lock(pending->mtx);
    pending->state = PendingRequest::State::Cancelled;
    release_error_breaks = pending->error_breaks_suppressed;
    pending->error_breaks_suppressed = false;
  }
  pending->cv.notify_all();
  erase_pending(request_id, pending);
  if (release_error_breaks)
    restore_error_breaks();
  return error;
}

bool send_pending_to_session(int64_t request_id, const std::string &op,
                             const std::string &payload, int32_t session_id,
                             bool suppress_error_breaks,
                             const std::shared_ptr<PendingRequest> &pending) {
  {
    std::lock_guard<std::mutex> lock(pending->mtx);
    if (pending->state != PendingRequest::State::Waiting)
      return false;
    pending->session_id = session_id;
    pending->session_count = 1;
  }
  if (suppress_error_breaks) {
    suppress_error_breaks_for_eval();
    bool abandoned = false;
    {
      std::lock_guard<std::mutex> lock(pending->mtx);
      abandoned = pending->state != PendingRequest::State::Waiting;
      if (!abandoned)
        pending->error_breaks_suppressed = true;
    }
    if (abandoned) {
      {
        std::lock_guard<std::mutex> lock(pending->mtx);
        pending->session_id = -1;
        pending->session_count = 0;
      }
      restore_error_breaks();
      return false;
    }
  }
  if (!debugger_send_request(payload, session_id)) {
    bool release_error_breaks = false;
    {
      std::lock_guard<std::mutex> lock(pending->mtx);
      pending->session_id = -1;
      pending->session_count = 0;
      release_error_breaks = pending->error_breaks_suppressed;
      pending->error_breaks_suppressed = false;
    }
    if (release_error_breaks)
      restore_error_breaks();
    return false;
  }
  record_sent_request(request_id, op);
  return true;
}

JV queue_pending_for_ready(int64_t request_id, const std::string &op,
                           const std::string &payload,
                           bool suppress_error_breaks,
                           const std::shared_ptr<PendingRequest> &pending) {
  {
    std::lock_guard<std::mutex> lock(pending->mtx);
    pending->payload = payload;
    pending->awaiting_ready = true;
    pending->suppress_error_breaks = suppress_error_breaks;
  }
  OperationLog::instance().log(
      LogSeverity::Info, OperationCategory::Transport,
      "game op \"" + op +
          "\" queued until the game process reports gda:ready "
          "(request_id " +
          std::to_string(request_id) + ")");
  JV queued(JV::object_tag);
  queued["request_id"] = JV(request_id);
  queued["result"] = JV("sent");
  queued["queued_for_ready"] = JV(true);
  return queued;
}

JV send_request(int64_t request_id, const std::string &op, const JV &params,
                bool suppress_error_breaks, bool wait_ready,
                 std::optional<int32_t> requested_session_id,
                const std::shared_ptr<PendingRequest> &pending) {
  if (!debugger_capture_initialized()) {
    return fail_pending_request(
        request_id, pending, error_json("debugger capture plugin not initialized"));
  }

  bool abandoned = false;
  {
    std::lock_guard<std::mutex> lock(pending->mtx);
    abandoned = pending->state != PendingRequest::State::Waiting;
  }
  if (abandoned)
    return fail_pending_request(
        request_id, pending,
        error_json("game request was abandoned before dispatch"));

  JV payload(JV::object_tag);
  payload[GDA_FIELD_REQUEST_ID] = JV(request_id);
  payload[GDA_FIELD_OP] = JV(op);
  payload[GDA_FIELD_PARAMS] = params;

  const std::string payload_text = payload.Dump();
  const auto active_sessions = debugger_active_session_ids();
  const auto ready_sessions = debugger_request_ready_session_ids();
  const SessionSelectionResult selection =
      select_game_session(ready_sessions, active_sessions, requested_session_id);
  if (selection.kind == SessionSelection::Ambiguous) {
    std::string ready_text;
    for (int32_t session_id : ready_sessions) {
      if (!ready_text.empty())
        ready_text += ", ";
      ready_text += std::to_string(session_id);
    }
    return fail_pending_request(
        request_id, pending,
        session_selection_error(
            "ambiguous_session",
            "multiple game sessions are ready; pass session_id to select one "
            "of " +
                ready_text,
            ready_sessions));
  }
  if (selection.kind == SessionSelection::InvalidSession) {
    return fail_pending_request(
        request_id, pending,
        session_selection_error(
            "invalid_session",
            "game session_id " +
                std::to_string(requested_session_id.value_or(-1)) +
                " is not active",
            active_sessions));
  }
  if (selection.kind == SessionSelection::Selected) {
    if (!send_pending_to_session(request_id, op, payload_text,
                                 selection.session_id, suppress_error_breaks,
                                 pending)) {
      JV error = error_json("failed to send game request to session " +
                            std::to_string(selection.session_id));
      error["code"] = JV("send_failed");
      error["retryable"] = JV(false);
      return fail_pending_request(request_id, pending, std::move(error));
    }
    JV result(JV::object_tag);
    result["request_id"] = JV(request_id);
    result["result"] = JV("sent");
    result["session_id"] = JV(static_cast<int64_t>(selection.session_id));
    return result;
  }

  const ReadyDecision ready_decision =
      selection.kind == SessionSelection::NotReady
          ? (wait_ready ? ReadyDecision::QueueForReady
                        : ReadyDecision::FailNotReady)
          : decide_game_request(
                static_cast<int>(ready_sessions.size()),
                static_cast<int>(ready_sessions.size()),
                static_cast<int>(active_sessions.size()), wait_ready);
  bool editor_playing_scene = false;
  if (ready_decision == ReadyDecision::FailNotRunning && wait_ready) {
    if (auto *editor = godot::EditorInterface::get_singleton())
      editor_playing_scene = editor->is_playing_scene();
  }
  if (should_queue_for_ready(ready_decision, wait_ready,
                             editor_playing_scene)) {
    return queue_pending_for_ready(request_id, op, payload_text,
                                   suppress_error_breaks, pending);
  }
  if (ready_decision == ReadyDecision::FailNotRunning) {
    return fail_pending_request(
        request_id, pending,
        error_json("game not running: no game process is attached — start "
                   "the game from the editor first (play the scene), then "
                   "retry; if the game was just started, wait a moment for "
                   "it to report ready"));
  }
  return fail_pending_request(
      request_id, pending,
      error_json(
          "game started but not ready: the game process has not reported gda "
          "ready yet — wait a moment after play, or verify the "
          "game project loads the game-develop-autopilot extension"));
}

JV dispatch_game_request(int64_t request_id, const std::string &op,
                         const JV &params, bool suppress_error_breaks,
                         bool wait_ready,
                         std::optional<int32_t> requested_session_id) {
  CommandQueue *queue = current_editor_queue();
  if (!queue)
    return error_json("editor command queue not initialized");
  auto pending = create_pending_request(request_id, op, requested_session_id);
  if (!queue->is_main_thread())
    return fail_pending_request(request_id, pending, error_json("game requests require editor main thread"));
  return send_request(request_id, op, params, suppress_error_breaks, wait_ready,
                      requested_session_id, pending);
}


constexpr int kCaptureKeepFiles = 20;
struct CaptureSaveOptions {
  bool save = false;
  std::string save_dir;
};

static const char b64_chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";


std::string base64_encode(const uint8_t *data, size_t len) {
  std::string result;
  result.reserve(((len + 2) / 3) * 4);
  for (size_t i = 0; i < len; i += 3) {
    int n = (i + 2 < len) ? 3 : (len - i);
    unsigned int val = static_cast<unsigned int>(data[i]) << 16;
    if (n > 1)
      val |= static_cast<unsigned int>(data[i + 1]) << 8;
    if (n > 2)
      val |= static_cast<unsigned int>(data[i + 2]);
    result += b64_chars[(val >> 18) & 0x3F];
    result += b64_chars[(val >> 12) & 0x3F];
    if (n > 1)
      result += b64_chars[(val >> 6) & 0x3F];
    else
      result += '=';
    if (n > 2)
      result += b64_chars[val & 0x3F];
    else
      result += '=';
  }
  return result;
}

void prune_capture_files(const godot::String &dir_path, int keep) {
  if (keep <= 0)
    return;
  if (!capture_retention::prune_allowed(
          util::to_std(dir_path),
          StoragePaths::captures_dir(util::current_project_root_path())))
    return;
  godot::Ref<godot::DirAccess> dir = godot::DirAccess::open(dir_path);
  if (dir.is_null())
    return;
  if (dir->list_dir_begin() != godot::OK)
    return;

  std::vector<std::pair<uint64_t, godot::String>> files;
  godot::String entry = dir->get_next();
  while (entry != godot::String()) {
    if (entry != "." && entry != ".." && !dir->current_is_dir() &&
        entry.begins_with("gda_capture") && entry.ends_with(".png")) {
      godot::String full_path = dir_path.path_join(entry);
      files.emplace_back(godot::FileAccess::get_modified_time(full_path), entry);
    }
    entry = dir->get_next();
  }
  dir->list_dir_end();

  if (files.size() <= static_cast<size_t>(keep))
    return;

  std::sort(files.begin(), files.end(),
            [](const std::pair<uint64_t, godot::String> &a,
               const std::pair<uint64_t, godot::String> &b) {
              if (a.first != b.first)
                return a.first > b.first;
              return a.second > b.second;
            });

  for (size_t i = static_cast<size_t>(keep); i < files.size(); ++i) {
    godot::Error err =
        godot::DirAccess::remove_absolute(dir_path.path_join(files[i].second));
    if (err != godot::OK) {
      OperationLog::instance().log_detailed(
          LogSeverity::Warning, OperationCategory::Operation,
          "prune_capture_files: failed to remove " +
              util::to_std(files[i].second),
          "path=" + util::to_std(files[i].second) +
              " error_code=" + std::to_string(static_cast<int>(err)));
    }
  }
}

std::string capture_save_dir_default() {
  return StoragePaths::captures_dir(util::current_project_root_path());
}

bool path_is_inside_gda_captures(const std::string &path) {
  const std::string captures_root = capture_save_dir_default();
  if (captures_root.empty())
    return false;
  bool escaped = false;
  const std::string lexical =
      util::project_path_lexical(util::project_path_slashes(path), escaped);
  if (escaped || lexical.empty())
    return false;
  return util::project_path_resolve_status(lexical, captures_root) ==
         util::ProjectPathResolveStatus::Inside;
}

std::string capture_save_stamp() {
  std::string date = "1970-01-01";
  std::string clock = "00:00:00";
  if (auto *time = godot::Time::get_singleton()) {
    date = util::to_std(time->get_date_string_from_system());
    clock = util::to_std(time->get_time_string_from_system());
  }
  std::string digits;
  for (char c : date) {
    if (c >= '0' && c <= '9')
      digits += c;
  }
  std::string clock_digits;
  for (char c : clock) {
    if (c >= '0' && c <= '9')
      clock_digits += c;
  }
  if (digits.size() != 8 || clock_digits.size() != 6)
    return "19700101-000000";
  return digits + "-" + clock_digits;
}

std::string next_capture_file_path(const std::string &absolute_dir) {
  if (absolute_dir.empty())
    return std::string();
  godot::DirAccess::make_dir_recursive_absolute(
      godot::String::utf8(absolute_dir.c_str()));
  static std::atomic<uint64_t> sequence{0};
  const std::string stamp = capture_save_stamp();
  for (int attempt = 0; attempt < 10000; ++attempt) {
    const uint64_t index = sequence.fetch_add(1) + 1;
    const std::string name =
        "gda_capture_" + stamp + "_" + std::to_string(index) + ".png";
    const std::string path = absolute_dir + "/" + name;
    if (!godot::FileAccess::file_exists(godot::String::utf8(path.c_str())))
      return path;
  }
  return std::string();
}

game_develop_autopilot::util::JsonValue capture_save_failure(const std::string &path,
                                    const std::string &reason) {
  return util::error_json("failed to save capture to " + path + ": " + reason);
}
bool resolve_capture_save_dir(const std::string &requested,
                              std::string *absolute_out,
                              std::string *error_out) {
  absolute_out->clear();
  error_out->clear();
  if (requested.empty()) {
    const std::string dir = capture_save_dir_default();
    if (dir.empty()) {
      *error_out = "GDA captures directory is unavailable";
      return false;
    }
    *absolute_out = dir;
    return true;
  }
  const std::string slashed = util::project_path_slashes(requested);
  if (util::project_path_is_absolute(slashed)) {
    bool escaped = false;
    const std::string lexical = util::project_path_lexical(slashed, escaped);
    if (!escaped && path_is_inside_gda_captures(lexical)) {
      *absolute_out = lexical;
      return true;
    }
  }
  const util::ProjectPath checked =
      util::normalize_project_path(requested, false, false);
  if (!checked.valid()) {
    *error_out = checked.error;
    return false;
  }
  if (checked.value.rfind("res://", 0) != 0) {
    *error_out = "save_dir must be a res:// path or the GDA captures directory";
    return false;
  }
  auto *settings = godot::ProjectSettings::get_singleton();
  if (!settings) {
    *error_out = "ProjectSettings is not available";
    return false;
  }
  *absolute_out = util::to_std(
      settings->globalize_path(godot::String::utf8(checked.value.c_str())));
  if (absolute_out->empty()) {
    *error_out = "failed to resolve save_dir inside the project root";
    return false;
  }
  return true;
}

game_develop_autopilot::util::JsonValue save_capture_bytes(const godot::PackedByteArray &bytes,
                                  const CaptureSaveOptions &options) {
  if (bytes.size() <= 0)
    return util::error_json("capture PNG buffer is empty");
  std::string dir;
  std::string reason;
  if (!resolve_capture_save_dir(options.save_dir, &dir, &reason))
    return util::error_json("path rejected: " + reason);
  const std::string path = next_capture_file_path(dir);
  if (path.empty())
    return util::error_json("failed to allocate a capture file name in " + dir);
  godot::Ref<godot::FileAccess> file = godot::FileAccess::open(
      godot::String::utf8(path.c_str()), godot::FileAccess::WRITE);
  if (file.is_null())
    return capture_save_failure(path, "destination file could not be opened");
  file->store_buffer(bytes);
  const godot::Error write_err = file->get_error();
  file->close();
  if (write_err != godot::OK)
    return capture_save_failure(
        path, "write failed (error code " +
                  std::to_string(static_cast<int>(write_err)) + ")");
  prune_capture_files(godot::String::utf8(dir.c_str()), kCaptureKeepFiles);
  game_develop_autopilot::util::JsonValue r(game_develop_autopilot::util::JsonValue::object_tag);
  r["saved_path"] = game_develop_autopilot::util::JsonValue(path);
  return r;
}
JV read_capture_file(const game_develop_autopilot::util::JsonValue &pending_result,
                     const game_develop_autopilot::util::JsonValue &options) {
  const auto &path = pending_result["path"].GetString();
  auto *os = godot::OS::get_singleton();
  if (!os) return error_json("capture cache unavailable");
  const auto root = util::to_std(os->get_cache_dir());
  const std::string prefix = root + "/gda_capture_session";
  if (root.empty() || path.compare(0, prefix.size(), prefix) != 0 ||
      path.size() <= prefix.size() + 4 || path.substr(path.size() - 4) != ".png" ||
      path.find_first_not_of("0123456789_", prefix.size()) != path.size() - 4 ||
      util::project_path_resolve_status(path, root) != util::ProjectPathResolveStatus::Inside)
    return error_json("invalid runtime capture path");
  godot::Ref<godot::FileAccess> file = godot::FileAccess::open(
      godot::String(path.c_str()), godot::FileAccess::READ);
  if (file.is_null() || !file->is_open()) {
    return error_json("failed to read captured file: " + path);
  }
  uint64_t length = file->get_length();
  if (length > GDA_CAPTURE_MAX_PNG_BYTES) {
    JV error = error_json("captured PNG exceeds the capture limit of " +
                          std::to_string(GDA_CAPTURE_MAX_PNG_BYTES) + " bytes");
    JV details(JV::object_tag);
    details["code"] = JV("capture_bytes_exceeded");
    error["structured_error"] = std::move(details);
    return error;
  }
  godot::PackedByteArray bytes = file->get_buffer(static_cast<int64_t>(length));
  file->close();
  if (!length || static_cast<uint64_t>(bytes.size()) != length)
    return error_json("captured file is empty or incomplete");
  std::string b64 = base64_encode(
      bytes.ptr(),
      static_cast<size_t>(bytes.size()));
  JV r(JV::object_tag);
  r["data"] = JV(std::move(b64));
  r["format"] = JV("png");
  if (auto *w = pending_result.Find("width"))
    r["width"] = *w;
  if (auto *h = pending_result.Find("height"))
    r["height"] = *h;
  r["path"] = JV(path);
  static constexpr const char *kCapturePassthroughFields[] = {
      "region", "annotated", "elements", "source_width",
      "source_height", "elements_truncated", "node_elements",
      "node_truncated", "when_satisfied_frame", "captured_frame"};
  for (const char *key : kCapturePassthroughFields) {
    if (auto *value_p = pending_result.Find(key))
      r[key] = *value_p;
  }
  CaptureSaveOptions save_options;
  if (auto *save_p = options.Find("save"); save_p && save_p->IsBool())
    save_options.save = save_p->GetBool();
  if (auto *dir_p = options.Find("save_dir");
      dir_p && dir_p->IsString() && !dir_p->GetString().empty()) {
    save_options.save_dir = dir_p->GetString();
    save_options.save = true;
  }
  if (save_options.save) {
    JV saved = save_capture_bytes(bytes, save_options);
    if (saved.Contains("error"))
      return saved;
    r["saved_path"] = saved["saved_path"];
  }
  if (r.Dump().size() > GDA_MAX_JSON_RESPONSE_BYTES) {
    JV error = error_json("capture response exceeds the JSON response limit of " +
                          std::to_string(GDA_MAX_JSON_RESPONSE_BYTES) + " bytes");
    JV details(JV::object_tag);
    details["code"] = JV("response_too_large");
    error["structured_error"] = std::move(details);
    return error;
  }
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Operation,
                            "runtime capture completed");
  return r;
}

void send_timeout_recovery(int32_t session_id, int64_t request_id) {
  if (session_id >= 0) {
    debugger_send_cancel(session_id, request_id);
    const auto breaked = debugger_breaked_session_ids();
    if (std::find(breaked.begin(), breaked.end(), session_id) != breaked.end()) {
      debugger_continue_session(session_id);
    }
  }
}

void schedule_timeout_recovery(int32_t session_id, int64_t request_id) {
  CommandQueue *queue = current_editor_queue();
  if (!queue || queue->is_closed())
    return;
  if (queue->is_main_thread()) {
    send_timeout_recovery(session_id, request_id);
    return;
  }
  try {
    queue->submit([session_id, request_id]() {
      send_timeout_recovery(session_id, request_id);
    });
  } catch (...) {
  }
}

}

int64_t request_sort_key(int64_t request_id) {
  return request_sort_key_internal(request_id);
}

size_t late_results_count() {
  return late_results_count_internal();
}

std::string late_result_summary(const game_develop_autopilot::util::JsonValue &response) {
  const game_develop_autopilot::util::JsonValue *source = response.Find(GDA_FIELD_ERROR);
  if (!source)
    source = response.Find(GDA_FIELD_RESULT);
  if (!source)
    source = response.Find("data");
  if (!source)
    return "";
  std::string text = source->Dump();
  if (text.size() > GDA_LATE_RESULT_SUMMARY_CHARS)
    text.resize(GDA_LATE_RESULT_SUMMARY_CHARS);
  return text;
}

void push_late_result(std::deque<LateResult> &buffer, LateResult entry,
                       size_t cap) {
  if (cap == 0)
    return;
  buffer.push_back(std::move(entry));
  while (buffer.size() > cap)
    buffer.pop_front();
}

game_develop_autopilot::util::JsonValue build_game_timeout_receipt(const GameTimeoutReceiptInput &input) {
  const std::string op_name = input.op.empty() ? "?" : input.op;
  std::string response_summary;
  if (input.last_channel_response_age_ms >= 0) {
    response_summary =
        "responses received for this request: " +
        std::to_string(input.responses_received) + ", last channel response " +
        std::to_string(input.last_channel_response_age_ms) +
        " ms ago, pending: " + std::to_string(input.pending_count);
  } else {
    response_summary = "no gda:response received on the channel yet, pending: " +
                       std::to_string(input.pending_count);
  }

  JV error;
  if (input.awaiting_ready) {
    error = error_json(
        "game op \"" + op_name + "\" timed out after " +
        std::to_string(input.timeout_ms) + " ms (request_id " +
        std::to_string(input.request_id) +
        ") — the game process is connected but never reported gda:ready "
        "while the request was queued (no gda:ready arrived during the "
        "wait): verify the game project loads the game-develop-autopilot "
        "extension, then wait a moment after play and retry; " +
        response_summary);
    JV details(JV::object_tag);
    details["code"] = JV("game_ready_timeout");
    details["retryable"] = JV(true);
    details["timeout_ms"] = JV(input.timeout_ms);
    debugger_ops::SessionReadiness state;
    const auto ids = debugger_active_session_ids();
    if (!ids.empty())
      state = debugger_ops::session_readiness(ids.front());
    const char *diagnosis = debugger_ops::ready_diagnosis(state);
    details["ready_diagnosis"] = JV(diagnosis);
    details["hello_attempts"] = JV(static_cast<int64_t>(state.hello_attempts));
    details["next_action"] = JV(
        std::string(diagnosis) == "extension_not_loaded"
            ? "verify the game project loads the game-develop-autopilot extension"
            : "wait for scene-ready, then retry");
    error["structured_error"] = std::move(details);
  } else {
    error = error_json(
        "game op \"" + op_name + "\" timed out after " +
        std::to_string(input.timeout_ms) + " ms (request_id " +
        std::to_string(input.request_id) + ") — sent to " +
        std::to_string(input.session_count) + " debug session(s); " +
        response_summary +
        "; the game process may be paused or physics-frozen (query "
        "runtime status), or the game project may not load the "
        "game-develop-autopilot extension. "
        "If the in-game script errored, a pending await may "
        "never complete — inspect "
        "the game log. The plugin cancelled the request and, when the "
        "debugger session was breaked, sent an engine continue so the "
        "game main thread is released.");
  }
  if (input.late_results.IsArray() && !input.late_results.GetArray().empty())
    error["late_results"] = input.late_results;
  if (!input.awaiting_ready && is_eval_op(op_name)) {
    JV details(JV::object_tag);
    details["code"] = JV("eval_timeout");
    details["timeout_ms"] = JV(input.timeout_ms);
    details["game_may_be_busy"] = JV(true);
    details["timeout_cause"] =
        JV(eval_timeout_cause_name(input.late_response_for_request,
                                   input.game_error_during_wait,
                                   input.last_channel_response_age_ms >= 0));
    details["note"] = JV(
        "the game process may still be occupied: the editor stopped waiting "
        "for the eval script, but a running GDScript call cannot be "
        "interrupted — the game main thread resumes only after the script "
        "returns");
    error["structured_error"] = std::move(details);
  }
  return error;
}

bool needs_error_break_suppression(const std::string &op,
                                   const std::string &action) {
  return op == std::string(GDA_OP_EVAL) && action == "script";
}

void suppress_error_breaks_for_eval() {
  bool first_owner = false;
  {
    std::lock_guard<std::mutex> lock(g_error_break_mtx);
    ++g_error_break_suppression_owners;
    first_owner = g_error_break_suppression_owners == 1;
  }
  if (!first_owner) {
    OperationLog::instance().log(
        LogSeverity::Debug, OperationCategory::Transport,
        "ignore-error-breaks suppression already active for a game eval "
        "script; skipping duplicate send");
    return;
  }

  const bool sent = broadcast_error_break_ignore(true);
  {
    std::lock_guard<std::mutex> lock(g_error_break_mtx);
    g_error_break_ignore_active = sent;
  }
  if (sent) {
    OperationLog::instance().log(
        LogSeverity::Info, OperationCategory::Transport,
        "ignore-error-breaks enabled for a game eval script");
  } else {
    OperationLog::instance().log(
        LogSeverity::Debug, OperationCategory::Transport,
        "ignore-error-breaks not enabled: no active game debug session");
  }
}

void restore_error_breaks() {
  bool send_false = false;
  {
    std::lock_guard<std::mutex> lock(g_error_break_mtx);
    if (g_error_break_suppression_owners > 0)
      --g_error_break_suppression_owners;
    if (g_error_break_suppression_owners == 0 && g_error_break_ignore_active) {
      g_error_break_ignore_active = false;
      send_false = true;
    }
  }
  if (!send_false)
    return;

  CommandQueue *queue = current_editor_queue();
  if (queue && !queue->is_closed()) {
    if (queue->is_main_thread()) {
      send_error_break_restore();
      return;
    }
    try {
      queue->submit([]() { send_error_break_restore(); });
      return;
    } catch (const std::exception &ex) {
      OperationLog::instance().log(
          LogSeverity::Warning, OperationCategory::Transport,
          "failed to schedule ignore-error-breaks restore: " +
              std::string(ex.what()));
      return;
    }
  }
  OperationLog::instance().log(
      LogSeverity::Warning, OperationCategory::Transport,
      "ignore-error-breaks restore skipped: editor command queue unavailable "
      "— error breaks may stay disabled in the game until it restarts");
}

game_develop_autopilot::util::JsonValue wait_pending_response(int64_t request_id, int64_t timeout_ms) {
  std::shared_ptr<PendingRequest> pending;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    auto it = g_pending.find(request_id);
    if (it != g_pending.end())
      pending = it->second;
  }
  if (!pending) {
    return error_json("pending request not found (request_id " +
                      std::to_string(request_id) + ")");
  }

  std::unique_lock<std::mutex> lock(pending->mtx);
  bool completed = pending->state != PendingRequest::State::Waiting;
  if (!completed && timeout_ms > 0)
    completed = pending->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                           [&]() {
                             return pending->state != PendingRequest::State::Waiting;
                           });
  if (!completed) {
    std::string op_name = pending->op;
    int32_t session_id = pending->session_id;
    int32_t session_count = pending->session_count;
    bool release_error_breaks = pending->error_breaks_suppressed;
    bool awaiting_ready = pending->awaiting_ready;
    int64_t responses_received = pending->responses_received;
    int64_t error_responses_at_dispatch = pending->error_responses_at_dispatch;
    int64_t timeout_ms_snapshot = pending->timeout_ms;
    pending->error_breaks_suppressed = false;
    pending->state = PendingRequest::State::Cancelled;
    lock.unlock();

    size_t pending_count = 0;
    {
      std::lock_guard<std::mutex> pending_lock(g_pending_mtx);
      pending_count = g_pending.size();
    }
    erase_pending(request_id, pending);

    int64_t last_response_ms = g_last_response_steady_ms.load();
    schedule_timeout_recovery(session_id, request_id);
    if (release_error_breaks)
      restore_error_breaks();

    GameTimeoutReceiptInput input;
    input.op = op_name;
    input.request_id = request_id;
    input.timeout_ms = timeout_ms > 0 ? timeout_ms : timeout_ms_snapshot;
    input.session_count = session_count;
    input.awaiting_ready = awaiting_ready;
    input.responses_received = responses_received;
    input.pending_count = static_cast<int64_t>(pending_count);
    input.last_channel_response_age_ms =
        last_response_ms >= 0 ? steady_now_ms() - last_response_ms : -1;
    input.late_response_for_request = late_results_contain(request_id);
    input.game_error_during_wait =
        g_game_error_responses.load() > error_responses_at_dispatch;
    input.late_results = late_results_snapshot();
    return build_game_timeout_receipt(input);
  }
  bool release_error_breaks = pending->error_breaks_suppressed;
  pending->error_breaks_suppressed = false;
  JV response = std::move(pending->response);
  lock.unlock();
  erase_pending(request_id, pending);
  if (release_error_breaks)
    restore_error_breaks();

  if (response.Contains("error")) {
    if (!response.At("error").IsString()) return error_json("invalid game error response");
    std::string error_text = response["error"].GetString();
    if (auto *ed = response.Find("error_details")) {
      if (ed->IsString()) {
        error_text +=
            "\n(game-side error details)\n" + ed->GetString();
      }
    }
    JV error = error_json(error_text);
    if (auto *code = response.Find("code"))
      error["code"] = *code;
    if (auto *se = response.Find("structured_error"))
      error["structured_error"] = *se;
    if (auto *dg = response.Find("diagnosis"))
      error["diagnosis"] = *dg;
    if (auto *hh = response.Find("hint"))
      error["hint"] = *hh;
    if (auto *re = response.Find("runtime_error"))
      error["runtime_error"] = *re;
    if (auto *erd = response.Find("error_details"))
      error["error_details"] = *erd;
    return error;
  }
  if (auto *result_p = util::find_result_or_data(response)) {
    JV result = std::move(*result_p);
    if (pending->op == GDA_OP_CAPTURE)
      return finalize_capture_response(result, pending->capture_options);
    if (pending->op == std::string(GDA_OP_STATUS) && result.IsObject()) {

      if (!result.Contains(GDA_FIELD_HEALTHY)) {
        if (auto *la = result.Find(GDA_FIELD_LAST_ACTIVITY_MS)) {
          if (la->IsInt()) {
            result[GDA_FIELD_HEALTHY] =
                JV(la->GetInt() < GDA_HEALTHY_ACTIVITY_THRESHOLD_MS);
          }
        }
      }

      bool physics_stalled = false;
      {
        std::lock_guard<std::mutex> lock(g_pending_mtx);
        if (auto *pf = result.Find("physics_frame")) {
          if (pf->IsInt()) {
            auto now = std::chrono::steady_clock::now();
            if (g_last_status_time_valid) {
              int64_t elapsed_ms =
                  std::chrono::duration_cast<std::chrono::milliseconds>(
                      now - g_last_status_time)
                      .count();
              bool fps_positive = false;
              if (auto *fps = result.Find("fps")) {
                if (fps->IsInt())
                  fps_positive = fps->GetInt() > 0;
                else if (fps->IsDouble())
                  fps_positive = fps->GetDouble() > 0.0;
              }
              if (pf->GetInt() == g_last_status_physics_frame &&
                  elapsed_ms >= PHYSICS_STALL_DETECT_MS && fps_positive) {
                physics_stalled = true;
              }
            }
            g_last_status_physics_frame = pf->GetInt();
            g_last_status_time = now;
            g_last_status_time_valid = true;
          }
        }
      }
      result["physics_stalled"] = JV(physics_stalled);
    }
    if (response.Find("runtime_error")) {
      JV merged = result;
      if (!merged.IsObject()) {
        JV wrapped(JV::object_tag);
        wrapped["value"] = std::move(merged);
        merged = std::move(wrapped);
      }
      if (auto *re = response.Find("runtime_error"))
        merged["runtime_error"] = *re;
      if (auto *ed = response.Find("error_details"))
        merged["error_details"] = *ed;
      if (auto *se = response.Find("structured_error"))
        merged["structured_error"] = *se;
      return carry_transport_fields(response, std::move(merged));
    }
    return carry_transport_fields(response, std::move(result));
  }
  return error_json("unexpected game response (missing result)");
}

bool wait_pending_completion(int64_t request_id, int64_t timeout_ms) {
  std::shared_ptr<PendingRequest> pending;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    auto it = g_pending.find(request_id);
    if (it != g_pending.end())
      pending = it->second;
  }
  if (!pending) {
    return false;
  }
  std::unique_lock<std::mutex> lock(pending->mtx);
  return pending->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                              [&]() {
                                return pending->state !=
                                       PendingRequest::State::Waiting;
                              });
}

bool discard_pending(int64_t request_id, std::string &out_detail) {
  std::shared_ptr<PendingRequest> pending;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    auto it = g_pending.find(request_id);
    if (it == g_pending.end()) {
      out_detail = "no pending request found for request_id " +
                   std::to_string(request_id);
      return false;
    }
    pending = it->second;
    g_pending.erase(it);
    std::lock_guard<std::mutex> ids(g_request_id_mtx);
    g_request_sort_keys.erase(request_id);
  }

  bool release_error_breaks = false;
  {
    std::lock_guard<std::mutex> lock(pending->mtx);
    if (pending->state == PendingRequest::State::Waiting)
      pending->state = PendingRequest::State::Cancelled;
    release_error_breaks = pending->error_breaks_suppressed;
    pending->error_breaks_suppressed = false;
  }
  pending->cv.notify_all();
  if (release_error_breaks)
    restore_error_breaks();

  out_detail = "discarded pending request_id " + std::to_string(request_id) +
               " (result expired)";
  OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Operation,
                            "discarded pending request_id " +
                                std::to_string(request_id) +
                                " (async game op response will be logged as a "
                                "late game response)");
  return true;
}

void set_editor_queue(game_develop_autopilot::CommandQueue *q) {
  if (!q) {
    cancel_all_pending("editor command queue closed while waiting for game response");
    std::lock_guard<std::mutex> lock(g_request_id_mtx);
    g_request_sort_keys.clear();
  }
  std::lock_guard<std::mutex> lock(g_editor_queue_mtx);
  g_editor_queue = q;
}

bool has_editor_queue() { return current_editor_queue() != nullptr; }

bool on_editor_main_thread() {
  CommandQueue *queue = current_editor_queue();
  return queue != nullptr && queue->is_main_thread();
}

game_develop_autopilot::util::JsonValue handle_gda_send(const std::string &op,
                               const game_develop_autopilot::util::JsonValue &params, int64_t timeout_ms,
                               bool suppress_error_breaks, bool wait_ready,
                                std::optional<int32_t> session_id) {
  if (!on_editor_main_thread()) return error_json("runtime requires editor main thread");
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    if (g_pending.size() >= kMaxPending)
      return error_json("too many pending game requests");
  }
  int64_t request_id = make_request_id();
  JV result = dispatch_game_request(request_id, op, params, suppress_error_breaks,
                                    wait_ready, session_id);
  if (result.Contains("error"))
    return result;
  int64_t effective_timeout_ms = timeout_ms;
  if (effective_timeout_ms > GDA_MAX_GAME_OP_TIMEOUT_MS)
    effective_timeout_ms = GDA_MAX_GAME_OP_TIMEOUT_MS;
  if (effective_timeout_ms < 1)
    effective_timeout_ms = GDA_DEFAULT_TIMEOUT_MS;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    const auto it = g_pending.find(request_id);
    if (it == g_pending.end()) return error_json("game request cancelled");
    auto &pending = *it->second;
    std::lock_guard<std::mutex> guard(pending.mtx);
    pending.timeout_ms = effective_timeout_ms + RESPONSE_GRACE_MS;
    pending.deadline_ms = steady_now_ms() + pending.timeout_ms;
    if (op == GDA_OP_CAPTURE) {
      pending.capture_options = JV(JV::object_tag);
      for (const char *key : {"save", "save_dir"})
        if (const auto *value = params.Find(key)) pending.capture_options[key] = *value;
    }
  }
  return JV::Object{{"ok", true}, {"pending", true}, {"request_id", request_id},
                    {"timeout_ms", effective_timeout_ms + RESPONSE_GRACE_MS}};
}

JV poll_response(int64_t request_id) {
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    const auto it = g_pending.find(request_id);
    if (it == g_pending.end())
      return JV::Object{{"ok", false}, {"error", "runtime request not found or already collected"},
                        {"request_id", request_id}};
    auto &pending = *it->second;
    std::lock_guard<std::mutex> guard(pending.mtx);
    if (pending.state == PendingRequest::State::Waiting &&
        (!pending.deadline_ms || steady_now_ms() < pending.deadline_ms))
      return JV::Object{{"ok", true}, {"pending", true}, {"request_id", request_id}};
  }
  JV result = wait_pending_response(request_id, 0);
  if (result.Contains("error")) {
    result["ok"] = JV(false);
    if (!result.Contains("request_id")) result["request_id"] = JV(request_id);
    return result;
  }
  return JV::Object{{"ok", true}, {"pending", false}, {"request_id", request_id},
                    {"result", std::move(result)}};
}

void process_pending() {
  const int64_t now = steady_now_ms();
  std::vector<int64_t> expired;
  std::vector<int64_t> checks;
  std::vector<int64_t> stale;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    for (const auto &[id, pending] : g_pending) {
      std::lock_guard<std::mutex> guard(pending->mtx);
      if (!pending->deadline_ms) continue;
      const bool done = pending->state != PendingRequest::State::Waiting;
      if (pending->self_check && (done || now >= pending->deadline_ms))
        checks.push_back(id);
      else if (done && now >= pending->deadline_ms + kResultRetentionMs)
        stale.push_back(id);
      else if (!done && now >= pending->deadline_ms)
        expired.push_back(id);
    }
  }
  for (auto id : stale) {
    std::string detail;
    discard_pending(id, detail);
  }
  for (auto id : checks) {
    auto result = poll_response(id);
    bool ok = !result.Contains("error");
    OperationLog::instance().log(ok ? LogSeverity::Info : LogSeverity::Warning, OperationCategory::Transport,
                              ok ? "runtime channel self-check ok" : "runtime channel self-check failed");
  }
  for (auto id : expired) {
    JV receipt = wait_pending_response(id, 0);
    if (!receipt.Contains("error")) continue;
    auto stored = std::make_shared<PendingRequest>();
    stored->response = std::move(receipt);
    stored->state = PendingRequest::State::Completed;
    stored->deadline_ms = now;
    stored->self_check = false;
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    if (g_pending.find(id) == g_pending.end())
      g_pending.emplace(id, std::move(stored));
  }
}

void run_channel_self_check(int32_t id) {
  const auto sent = handle_gda_send("status", JV(JV::object_tag), 1500, false, true, id);
  if (sent.Contains("error")) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Transport,
                              "runtime channel self-check failed to send");
    return;
  }
  std::lock_guard<std::mutex> lock(g_pending_mtx);
  auto it = g_pending.find(sent.At("request_id").GetInt());
  if (it != g_pending.end()) {
    std::lock_guard<std::mutex> pending_lock(it->second->mtx);
    it->second->self_check = true;
  }
}

void on_session_ready(int32_t session_id) {
  struct ReplayItem {
    std::shared_ptr<PendingRequest> pending;
    int64_t request_id = 0;
    std::string op;
    std::string payload;
    std::optional<int32_t> requested_session_id;
    bool suppress_error_breaks = false;
  };
  std::vector<ReplayItem> replay_items;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    for (auto &entry : g_pending) {
      const std::shared_ptr<PendingRequest> &pending = entry.second;
      std::lock_guard<std::mutex> pending_lock(pending->mtx);
      if (!pending->awaiting_ready ||
          pending->state != PendingRequest::State::Waiting)
        continue;
      if (pending->requested_session_id.has_value() &&
          *pending->requested_session_id != session_id)
        continue;
      ReplayItem item;
      item.pending = pending;
      item.request_id = entry.first;
      item.op = pending->op;
      item.payload = pending->payload;
      item.requested_session_id = pending->requested_session_id;
      item.suppress_error_breaks = pending->suppress_error_breaks;
      replay_items.push_back(std::move(item));
    }
  }
  if (replay_items.empty())
    return;
  OperationLog::instance().log(
      LogSeverity::Info, OperationCategory::Transport,
      "gda:ready received (session " + std::to_string(session_id) + "): " +
          std::to_string(replay_items.size()) +
          " queued game op(s) to replay");
  const auto active_sessions = debugger_active_session_ids();
  const auto ready_sessions = debugger_request_ready_session_ids();
  for (ReplayItem &item : replay_items) {
    const SessionSelectionResult selection = select_game_session(
        ready_sessions, active_sessions, item.requested_session_id);
    if (selection.kind == SessionSelection::Ambiguous) {
      JV error = session_selection_error(
          "ambiguous_session",
          "multiple game sessions became ready; pass session_id to select one",
          ready_sessions);
      {
        std::lock_guard<std::mutex> lock(item.pending->mtx);
        item.pending->state = PendingRequest::State::Completed;
        item.pending->response = std::move(error);
      }
      item.pending->cv.notify_all();
      continue;
    }
    if (selection.kind == SessionSelection::InvalidSession) {
      JV error = session_selection_error(
          "invalid_session",
          "game session_id " + std::to_string(*item.requested_session_id) +
              " is no longer active",
          active_sessions);
      {
        std::lock_guard<std::mutex> lock(item.pending->mtx);
        item.pending->state = PendingRequest::State::Completed;
        item.pending->response = std::move(error);
      }
      item.pending->cv.notify_all();
      continue;
    }
    if (selection.kind != SessionSelection::Selected)
      continue;
    if (send_pending_to_session(item.request_id, item.op, item.payload,
                                selection.session_id,
                                item.suppress_error_breaks, item.pending)) {
      {
        std::lock_guard<std::mutex> lock(item.pending->mtx);
        item.pending->awaiting_ready = false;
      }
      OperationLog::instance().log(
          LogSeverity::Info, OperationCategory::Transport,
          "queued game op \"" + item.op + "\" replayed after gda:ready " +
              "(request_id " + std::to_string(item.request_id) +
              ", session " + std::to_string(selection.session_id) + ")");
      continue;
    }
    OperationLog::instance().log(
        LogSeverity::Warning, OperationCategory::Transport,
        "queued game op \"" + item.op +
            "\" could not be replayed; waiting for the next gda:ready "
            "(request_id " +
            std::to_string(item.request_id) + ")");
  }
}

game_develop_autopilot::util::JsonValue finalize_capture_response(const game_develop_autopilot::util::JsonValue &pending_result,
                                         const game_develop_autopilot::util::JsonValue &options) {
  if (pending_result.Contains("error"))
    return pending_result;
  if (!pending_result.IsObject())
    return error_json("unexpected capture response");
  auto *path_p = pending_result.Find("path");
  if (!path_p || !path_p->IsString())
    return error_json("capture response missing path");

  if (!on_editor_main_thread()) return error_json("capture requires editor main thread");
  return read_capture_file(pending_result, options);
}


void handle_game_response(const std::string &json_str, int32_t session_id) {
  g_last_response_steady_ms.store(steady_now_ms());
  JV parsed;
  if (!util::try_parse_json(json_str, parsed) || !parsed.IsObject()) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Operation,
        "game response discarded: payload is not a JSON object");
    return;
  }
  auto *rid = parsed.Find("request_id");
  if (!rid || !rid->IsInt()) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Operation,
        "game response discarded: missing or non-integer request_id");
    return;
  }
  const int64_t request_id = rid->GetInt();
  auto *cancel_field = parsed.Find("is_cancel");
  auto *cancelled_field = parsed.Find("cancelled");
  if ((cancel_field && cancel_field->IsBool() && cancel_field->GetBool()) ||
      (cancelled_field && cancelled_field->IsBool() && cancelled_field->GetBool())) {
    return;
  }
  auto *op_field = parsed.Find("op");
  const std::string response_op = op_field && op_field->IsString() ? op_field->GetString() : std::string();
  std::shared_ptr<PendingRequest> pending;
  {
    std::lock_guard<std::mutex> lock(g_pending_mtx);
    auto it = g_pending.find(request_id);
    if (it != g_pending.end()) pending = it->second;
  }
  if (!pending) {
    record_late_result(request_id, parsed);
    return;
  }
  const auto snapshot = runtime::snapshot_pending_response(*pending);
  if (runtime::response_session_mismatches(snapshot, session_id)) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Operation,
        "game response session mismatch discarded (request_id " + std::to_string(request_id) + ")");
    return;
  }
  if (runtime::response_op_mismatches(snapshot, response_op)) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::Operation,
        "game response op mismatch discarded (request_id " + std::to_string(request_id) + ")");
    return;
  }
  bool late_response = false;
  bool release_breaks = false;
  {
    std::lock_guard<std::mutex> lock(pending->mtx);
    ++pending->responses_received;
    if (pending->state != PendingRequest::State::Waiting) late_response = true;
    else {
      pending->response = std::move(parsed);
      release_breaks = pending->error_breaks_suppressed;
      pending->error_breaks_suppressed = false;
      pending->state = PendingRequest::State::Completed;
    }
  }
  if (release_breaks) restore_error_breaks();
  if (late_response) {
    record_late_result(request_id, parsed);
    return;
  }
  pending->cv.notify_all();
}

}

}
