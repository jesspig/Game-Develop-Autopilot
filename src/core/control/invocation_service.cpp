#include "core/control/invocation_service.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/control/control_types.hpp"
#include "core/export_guard.hpp"
#include "core/observability/operation_log.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "util/api_host_context.hpp"

namespace gda {
namespace control {

FixedClock::FixedClock(std::int64_t now_ms) : now_ms_(now_ms) {}

void FixedClock::set(std::int64_t now_ms) { now_ms_ = now_ms; }

std::int64_t FixedClock::now_ms() const { return now_ms_; }

void StaticExportProbe::set(bool exporting) { exporting_ = exporting; }

bool StaticExportProbe::exporting() const { return exporting_; }

std::int64_t SystemClock::now_ms() const {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

bool ExportGuardProbe::exporting() const {
  return game_develop_autopilot::ExportGuard::is_exporting();
}

InvocationService::InvocationService(InvocationDeps deps)
    : deps_(deps), ledger_(deps.ledger) {
  if (!deps_.project_root_provider) {
    deps_.project_root_provider = []() {
      return game_develop_autopilot::util::api_host_project_root();
    };
  }
}

InvocationDeps InvocationService::deps_snapshot() const {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  return deps_;
}

void InvocationService::set_clock(Clock *clock) {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  deps_.clock = clock;
}

void InvocationService::set_export_probe(ExportProbe *probe) {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  deps_.export_probe = probe;
}

void InvocationService::set_sink(InvocationSink *sink) {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  deps_.sink = sink;
}

void InvocationService::set_project_root_provider(
    std::function<std::string()> provider) {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  deps_.project_root_provider = std::move(provider);
}

void InvocationService::set_desensitize(bool enabled) {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  deps_.desensitize = enabled;
}

void InvocationService::set_ledger(RequestLedger *ledger) {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  ledger_ = ledger;
}

RequestLedger &InvocationService::ledger() {
  std::lock_guard<std::mutex> lock(deps_mutex_);
  return ledger_ == nullptr ? owned_ledger_ : *ledger_;
}

std::int64_t InvocationService::now_ms() const {
  const InvocationDeps deps = deps_snapshot();
  return deps.clock == nullptr ? 0 : deps.clock->now_ms();
}

std::int64_t InvocationService::record_error(const std::string &request_id) {
  return ledger().record_error(LedgerOwner(), request_id, now_ms());
}

std::int64_t InvocationService::consume_new_errors(
    const std::string &request_id) {
  return ledger().consume_new_errors(LedgerOwner(), request_id, now_ms());
}

void InvocationService::clear_errors() {
  ledger().clear_errors(LedgerOwner());
}

InvocationResult InvocationService::reject(const std::string &request_id,
                                           gcp::ErrorCode code,
                                           const std::string &message,
                                           const LedgerOwner &owner) {
  InvocationResult result;
  result.status = gcp::Status::error;
  result.error = code;
  result.error_message = message;
  ledger().record_error(owner, request_id, now_ms());
  result.artifact = make_artifact(message, request_id);
  return result;
}

void InvocationService::finalize(InvocationResult &result,
                                 const std::string &request_id,
                                 const LedgerOwner &owner) {
  if (result.status == gcp::Status::error || result.error != gcp::ErrorCode::none) {
    ledger().record_error(owner, request_id, now_ms());
  }
  if (deps_snapshot().desensitize) {
    result.payload = sanitize_text(result.payload);
    result.error_message = sanitize_text(result.error_message);
  }
  result.artifact =
      make_artifact(result.payload.empty() ? result.error_message
                                           : result.payload,
                    result.task_id.empty() ? request_id : result.task_id);
}

InvocationResult InvocationService::invoke(const InvocationRequest &request) {
  std::lock_guard<std::mutex> dispatch_lock(invoke_mutex_);
  const LedgerOwner owner = request.connection_id == 0
      ? LedgerOwner{}
      : LedgerOwner{request.connection_id, request.instance_id, request.generation};
  const InvocationDeps deps = deps_snapshot();
  if (deps.sink == nullptr) {
    return reject(request.request_id, gcp::ErrorCode::result_unknown,
                  "no dispatch sink", owner);
  }
  if (deps.export_probe != nullptr && deps.export_probe->exporting()) {
    return reject(request.request_id, gcp::ErrorCode::export_in_progress,
                  "export in progress", owner);
  }
  const std::string project = deps.project_root_provider
      ? deps.project_root_provider()
      : std::string();
  std::string lock_project;
  if (!project.empty()) {
    ProjectLockOwner lock_owner;
    lock_owner.request_id = request.request_id;
    lock_owner.client_run_id = request.client_run_id;
    lock_owner.client_project = request.client_project;
    lock_owner.connection_id = request.connection_id;
    lock_owner.pid = game_develop_autopilot::util::api_host_process_id();
    const ProjectLockResult acquired =
        owned_project_lock_.acquire(project, lock_owner, now_ms());
    if (acquired.status != ProjectLockStatus::kAcquired) {
      game_develop_autopilot::util::JsonValue data(
          game_develop_autopilot::util::JsonValue::object_tag);
      data["project_root"] = game_develop_autopilot::util::JsonValue(project);
      data["holder"] = game_develop_autopilot::util::JsonValue(
          acquired.holder.describe());
      game_develop_autopilot::OperationLog::instance().log_typed(
          game_develop_autopilot::LogSeverity::Warning,
          game_develop_autopilot::OperationCategory::Operation,
          "operation.lock.busy", "control", "project operation is busy",
          std::move(data));
      return reject(request.request_id, gcp::ErrorCode::project_busy,
                    "project operation busy: " + acquired.holder.describe(), owner);
    }
    game_develop_autopilot::util::JsonValue data(
        game_develop_autopilot::util::JsonValue::object_tag);
    data["project_root"] = game_develop_autopilot::util::JsonValue(project);
    data["owner"] = game_develop_autopilot::util::JsonValue(
        acquired.holder.describe());
    game_develop_autopilot::OperationLog::instance().log_typed(
        game_develop_autopilot::LogSeverity::Info,
        game_develop_autopilot::OperationCategory::Operation,
        "operation.lock.acquired", "control", "project operation lock acquired",
        std::move(data));
    lock_project = project;
  }
  InvocationResult result = deps.sink->dispatch(request);
  if (!lock_project.empty()) {
    if (result.status == gcp::Status::pending && !result.task_id.empty()) {
      owned_project_lock_.bind_task(lock_project, request.request_id,
                                    result.task_id);
      std::lock_guard<std::mutex> lock(pending_locks_mutex_);
      pending_locks_[result.task_id] = PendingLock{lock_project, request.request_id};
    } else {
      owned_project_lock_.release(lock_project, request.request_id);
      game_develop_autopilot::util::JsonValue data(
          game_develop_autopilot::util::JsonValue::object_tag);
      data["project_root"] = game_develop_autopilot::util::JsonValue(lock_project);
      game_develop_autopilot::OperationLog::instance().log_typed(
          game_develop_autopilot::LogSeverity::Info,
          game_develop_autopilot::OperationCategory::Operation,
          "operation.lock.released", "control", "project operation lock released",
          std::move(data));
    }
  }
  if (request.deferred && result.status == gcp::Status::pending &&
      !result.task_id.empty() && deps.jobs != nullptr) {
    const TaskKey key{request.instance_id, request.generation, result.task_id};
    if (!deps.jobs->exists(key)) {
      deps.jobs->create(request.instance_id, request.generation,
                         result.task_id, 0, now_ms(), TaskOwner{
                             request.connection_id, request.client_run_id,
                             request.client_project, request.request_id});
    }
  }
  finalize(result, request.request_id, owner);
  return result;
}

bool InvocationService::release_task(const std::string &task_id) {
  std::lock_guard<std::mutex> dispatch_lock(invoke_mutex_);
  PendingLock pending;
  {
    std::lock_guard<std::mutex> lock(pending_locks_mutex_);
    const auto found = pending_locks_.find(task_id);
    if (found == pending_locks_.end()) return false;
    pending = found->second;
    pending_locks_.erase(found);
  }
  const bool released =
      owned_project_lock_.release(pending.project, pending.request_id);
  if (released) {
    game_develop_autopilot::util::JsonValue data(
        game_develop_autopilot::util::JsonValue::object_tag);
    data["project_root"] = game_develop_autopilot::util::JsonValue(pending.project);
    data["task_id"] = game_develop_autopilot::util::JsonValue(task_id);
    game_develop_autopilot::OperationLog::instance().log_typed(
        game_develop_autopilot::LogSeverity::Info,
        game_develop_autopilot::OperationCategory::Operation,
        "operation.lock.released", "control", "project operation lock released",
        std::move(data));
  }
  return released;
}

ProjectOperationLock &InvocationService::project_lock() {
  return owned_project_lock_;
}

InvocationResult InvocationService::cancel(const std::string &instance_id,
                                           std::int64_t generation,
                                           const std::string &task_id,
                                           const LedgerOwner &owner,
                                           const std::string &request_id,
                                           const TaskOwner &task_owner) {
  const auto &id = request_id.empty() ? task_id : request_id;
  const InvocationDeps deps = deps_snapshot();
  if (deps.jobs == nullptr) {
    return reject(id, gcp::ErrorCode::task_not_found, "no job service", owner);
  }
  const TaskKey key{instance_id, generation, task_id};
  {
    game_develop_autopilot::util::JsonValue data(
        game_develop_autopilot::util::JsonValue::object_tag);
    data["instance_id"] = game_develop_autopilot::util::JsonValue(instance_id);
    data["generation"] = game_develop_autopilot::util::JsonValue(generation);
    data["task_id"] = game_develop_autopilot::util::JsonValue(task_id);
    game_develop_autopilot::OperationLog::instance().log_typed(
        game_develop_autopilot::LogSeverity::Info,
        game_develop_autopilot::OperationCategory::Operation,
        "operation.cancel_requested", "control", "task cancel requested",
        std::move(data));
  }
  if (!deps.jobs->exists(key)) {
    return reject(id, gcp::ErrorCode::task_not_found, "task not found", owner);
  }
  if (task_owner.connection_id == 0 && task_owner.client_run_id.empty() &&
      task_owner.client_project.empty() && task_owner.request_id.empty()) {
    return reject(id, gcp::ErrorCode::result_unknown,
                  "task owner is required", owner);
  }
  if (!deps.jobs->is_owner(key, task_owner)) {
    return reject(id, gcp::ErrorCode::task_not_found,
                  "task is owned by another caller", owner);
  }
  if (deps.jobs->stop_execution(key, now_ms())) {
    release_task(task_id);
    InvocationResult result;
    result.task_id = task_id;
    result.payload = "cancelled";
    finalize(result, id, owner);
    return result;
  }
  return reject(id, gcp::ErrorCode::result_unknown,
                "task cannot be stopped; query the original result", owner);
}

} // namespace control
} // namespace gda
