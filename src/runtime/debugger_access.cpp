#include "runtime/debugger_access.hpp"
#include "runtime/debugger_ops.hpp"
#include "runtime/gda_protocol.hpp"
#include <cstdint>
#include <godot_cpp/classes/editor_debugger_session.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include "util/json_value.hpp"
#include <mutex>
#include <string>
#include <vector>

namespace game_develop_autopilot {

namespace {

std::mutex g_request_backend_mtx;
std::shared_ptr<const DebuggerRequestBackend> g_request_backend;

std::shared_ptr<const DebuggerRequestBackend> request_backend() {
  std::lock_guard<std::mutex> lock(g_request_backend_mtx);
  return g_request_backend;
}

using debugger_ops::DebugCapturePlugin;

godot::Ref<godot::EditorDebuggerSession> active_session(int32_t id) {
  auto *plugin = DebugCapturePlugin::get_instance();
  if (!plugin || !plugin->has_session(id)) return {};
  auto session = plugin->get_session(id);
  if (session.is_null() || !session->is_active()) return {};
  return session;
}

std::vector<DebuggerSessionSnapshot> engine_sessions() {
  std::vector<DebuggerSessionSnapshot> snapshots;
  auto *plugin = DebugCapturePlugin::get_instance();
  if (!plugin) return snapshots;
  for (int32_t id : plugin->get_session_ids()) {
    const auto session = plugin->get_session(id);
    if (session.is_valid())
      snapshots.push_back({id, session->is_active(), plugin->is_session_ready(id),
                           plugin->is_session_scene_ready(id)});
  }
  return snapshots;
}

}

void set_debugger_request_backend(
    std::shared_ptr<const DebuggerRequestBackend> backend) {
  std::lock_guard<std::mutex> lock(g_request_backend_mtx);
  g_request_backend = std::move(backend);
}

void clear_debugger_request_backend() {
  std::lock_guard<std::mutex> lock(g_request_backend_mtx);
  g_request_backend.reset();
}

bool debugger_capture_initialized() {
  return request_backend() != nullptr || DebugCapturePlugin::get_instance() != nullptr;
}

bool debugger_send_request(const std::string &payload, int32_t session_id) {
  if (auto backend = request_backend()) {
    return backend->send_request(session_id, payload);
  }
  const auto session = active_session(session_id);
  if (session.is_null()) return false;
  godot::Array data;
  data.push_back(godot::String::utf8(payload.c_str()));
  session->send_message(godot::String(GDA_MSG_REQUEST.data()), data);
  return true;
}

std::vector<int32_t> debugger_active_session_ids() {
  auto backend = request_backend();
  const auto snapshots = backend ? backend->sessions() : engine_sessions();
  std::vector<int32_t> ids;
  for (const auto &snapshot : snapshots) {
    if (snapshot.active) {
      ids.push_back(snapshot.id);
    }
  }
  return ids;
}

std::vector<int32_t> debugger_request_ready_session_ids() {
  auto backend = request_backend();
  const auto snapshots = backend ? backend->sessions() : engine_sessions();
  std::vector<int32_t> ids;
  for (const auto &snapshot : snapshots) {
    if (snapshot.active && snapshot.ready) {
      ids.push_back(snapshot.id);
    }
  }
  return ids;
}

int32_t debugger_active_session_count() {
  return static_cast<int32_t>(debugger_active_session_ids().size());
}

int32_t debugger_ready_session_count() {
  auto backend = request_backend();
  const auto snapshots = backend ? backend->sessions() : engine_sessions();
  int32_t count = 0;
  for (const auto &snapshot : snapshots) {
    if (snapshot.active && snapshot.ready) {
      ++count;
    }
  }
  return count;
}

int32_t debugger_scene_ready_session_count() {
  auto backend = request_backend();
  const auto snapshots = backend ? backend->sessions() : engine_sessions();
  int32_t count = 0;
  for (const auto &snapshot : snapshots) {
    if (snapshot.active && snapshot.scene_ready) {
      ++count;
    }
  }
  return count;
}

bool debugger_broadcast_engine_command(const godot::String &command,
                                       const godot::Array &data) {
  auto *plugin = DebugCapturePlugin::get_instance();
  if (!plugin) return false;
  bool sent = false;
  for (const int32_t id : plugin->get_session_ids()) {
    const auto target = plugin->get_session(id);
    if (!target.is_valid() || !target->is_active()) {
      if (target.is_valid()) plugin->forget_ready_session(id);
      continue;
    }
    if (!plugin->is_session_ready(id)) continue;
    target->send_message(command, data);
    sent = true;
  }
  return sent;
}

game_develop_autopilot::util::JsonValue build_cancel_request_body(int64_t request_id) {
  game_develop_autopilot::util::JsonValue cancel_body(game_develop_autopilot::util::JsonValue::object_tag);
  cancel_body[GDA_FIELD_REQUEST_ID] = game_develop_autopilot::util::JsonValue(request_id);
  cancel_body[GDA_FIELD_OP] = game_develop_autopilot::util::JsonValue(std::string(GDA_OP_CANCEL));
  cancel_body[GDA_FIELD_IS_CANCEL] = game_develop_autopilot::util::JsonValue(true);
  game_develop_autopilot::util::JsonValue params(game_develop_autopilot::util::JsonValue::object_tag);
  params[GDA_FIELD_REQUEST_ID] = game_develop_autopilot::util::JsonValue(request_id);
  cancel_body[GDA_FIELD_PARAMS] = std::move(params);
  return cancel_body;
}

void debugger_send_cancel(int32_t session_id, int64_t request_id) {
  if (auto backend = request_backend()) {
    bool active = false;
    for (const auto &snapshot : backend->sessions()) {
      if (snapshot.id == session_id && snapshot.active) {
        active = true;
        break;
      }
    }
    if (active) backend->send_cancel(session_id, request_id);
    return;
  }
  debugger_send_request(build_cancel_request_body(request_id).Dump(), session_id);
}

std::vector<int32_t> debugger_breaked_session_ids() {
  std::vector<int32_t> ids;
  for (int32_t id : debugger_active_session_ids()) {
    const auto session = active_session(id);
    if (session.is_valid() && session->is_breaked()) ids.push_back(id);
  }
  return ids;
}

void debugger_continue_session(int32_t id) {
  const auto session = active_session(id);
  if (session.is_valid() && session->is_breaked())
    session->send_message("continue", godot::Array());
}

bool debugger_reload_scripts(int32_t id, const std::vector<std::string> &paths) {
  auto *plugin = DebugCapturePlugin::get_instance();
  const auto session = active_session(id);
  if (!plugin || session.is_null() || !plugin->is_session_ready(id)) return false;
  godot::Array data;
  for (const auto &path : paths) data.push_back(godot::String::utf8(path.c_str()));
  session->send_message(paths.empty() ? "reload_all_scripts" : "reload_scripts", data);
  return true;
}

}
