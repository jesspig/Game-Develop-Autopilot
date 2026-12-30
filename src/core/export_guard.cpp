#include "export_guard.hpp"

#include <chrono>
#include <mutex>
#include <vector>

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>

#include "core/observability/operation_log.hpp"


namespace game_develop_autopilot {

namespace {
std::mutex g_registry_mutex;
std::vector<ExportState *> g_registry;

void register_state(ExportState *state) {
  std::lock_guard<std::mutex> lock(g_registry_mutex);
  g_registry.push_back(state);
}

void unregister_state(ExportState *state) {
  std::lock_guard<std::mutex> lock(g_registry_mutex);
  for (auto it = g_registry.begin(); it != g_registry.end(); ++it) {
    if (*it == state) {
      g_registry.erase(it);
      return;
    }
  }
}

void remove_export_lock() {
  if (!godot::FileAccess::file_exists("res://.gda/run/export.lock")) {
    return;
  }
  godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
  if (settings == nullptr) {
    return;
  }
  godot::DirAccess::remove_absolute(
      settings->globalize_path("res://.gda/run/export.lock"));
}

bool write_export_lock() {
  godot::Ref<godot::DirAccess> dir = godot::DirAccess::open("res://");
  if (dir.is_null() ||
      dir->make_dir_recursive("res://.gda/run") != godot::OK) {
    return false;
  }
  godot::Ref<godot::FileAccess> lock = godot::FileAccess::open(
      "res://.gda/run/export.lock", godot::FileAccess::WRITE);
  if (lock.is_null()) {
    return false;
  }
  bool ok = lock->store_line("state=exporting");
  if (godot::OS::get_singleton() != nullptr) {
    const bool pid_ok = lock->store_line(
        "pid=" + godot::String::num_int64(
                     godot::OS::get_singleton()->get_process_id()));
    ok = pid_ok && ok;
  }
  return ok;
}
} // namespace

int64_t monotonic_now_ns() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

ExportState::ExportState() { register_state(this); }

ExportState::~ExportState() { unregister_state(this); }

ExportState::ExportState(ControlledTag) : controlled_(true) { register_state(this); }

ExportState::Scope::Scope(ExportState &owner) : owner_(owner) {
  owner_.acquire();
}

ExportState::Scope::~Scope() { owner_.release(); }

void ExportState::acquire() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (active_scopes_ == 0) {
    began_ns_ = monotonic_now_ns();
  }
  ++active_scopes_;
}

void ExportState::release() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (active_scopes_ > 0) {
    --active_scopes_;
  }
}

bool ExportState::exporting() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return active_scopes_ > 0;
}

int64_t ExportState::held_ms(int64_t now_ns) const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (active_scopes_ == 0) {
    return 0;
  }
  const int64_t held_ns = now_ns - began_ns_;
  return held_ns > 0 ? held_ns / 1000000 : 0;
}

ExportGuard::ExportGuard() : state_(ExportState::ControlledTag{}) {}

ExportGuard::~ExportGuard() {
  export_scopes_.clear();
  remove_export_lock();
}

godot::String ExportGuard::_get_name() const { return "GDA Export Guard"; }

ExportGuard::ScanResult
ExportGuard::scan_states(const std::vector<ExportState *> &states,
                         int64_t now_ns) {
  ScanResult result;
  for (ExportState *state : states) {
    if (state == nullptr || !state->exporting()) {
      continue;
    }
    result.exporting = true;
    ++result.active_states;
    const int64_t held = state->held_ms(now_ns);
    if (held > result.max_held_ms) {
      result.max_held_ms = held;
    }
  }
  return result;
}

bool ExportGuard::is_exporting() {
  std::lock_guard<std::mutex> lock(g_registry_mutex);
  std::vector<ExportState *> controlled;
  for (ExportState *state : g_registry) {
    if (state != nullptr && state->controlled_) {
      controlled.push_back(state);
    }
  }
  const std::vector<ExportState *> &states =
      controlled.empty() ? g_registry : controlled;
  return scan_states(states, monotonic_now_ns()).exporting;
}

void ExportGuard::_export_begin(const godot::PackedStringArray &, bool,
                                 const godot::String &, uint32_t) {
  export_scopes_.push_back(std::make_unique<ExportState::Scope>(state_));
  if (!write_export_lock()) {
    OperationLog::instance().log(
        LogSeverity::Error, OperationCategory::System,
        "Export lock file creation failed: res://.gda/run/export.lock");
  }
}

void ExportGuard::_export_end() {
  if (!export_scopes_.empty()) {
    export_scopes_.pop_back();
  }
  if (!export_scopes_.empty()) {
    return;
  }
  remove_export_lock();
}

} // namespace game_develop_autopilot
