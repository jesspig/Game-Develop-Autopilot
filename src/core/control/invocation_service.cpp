#include "core/control/invocation_service.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/control/control_types.hpp"
#include "core/export_guard.hpp"
#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {

FixedClock::FixedClock(std::int64_t now_ms) : now_ms_(now_ms) {}

void FixedClock::set(std::int64_t now_ms) { now_ms_ = now_ms; }

std::int64_t FixedClock::now_ms() const { return now_ms_; }

void StaticExportProbe::set(bool exporting) { exporting_ = exporting; }

bool StaticExportProbe::exporting() const { return exporting_; }

void StaticRiskProbe::add(const std::string &tool) { tools_.push_back(tool); }

bool StaticRiskProbe::high_risk(const std::string &tool) const {
  for (const std::string &candidate : tools_) {
    if (candidate == tool) {
      return true;
    }
  }
  return false;
}

std::int64_t SystemClock::now_ms() const {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

bool ExportGuardProbe::exporting() const {
  return game_develop_autopilot::ExportGuard::is_exporting();
}

CatalogRiskProbe::CatalogRiskProbe(const CatalogService *catalog)
    : catalog_(catalog) {}

bool CatalogRiskProbe::high_risk(const std::string &tool) const {
  if (catalog_ == nullptr) {
    return false;
  }
  const std::optional<CatalogEntry> entry = catalog_->describe(tool);
  return entry.has_value() && entry->high_risk;
}

InvocationService::InvocationService(InvocationDeps deps)
    : deps_(deps), ledger_(deps.ledger) {}

void InvocationService::set_clock(Clock *clock) { deps_.clock = clock; }

void InvocationService::set_export_probe(ExportProbe *probe) {
  deps_.export_probe = probe;
}

void InvocationService::set_risk_probe(RiskProbe *probe) {
  deps_.risk_probe = probe;
}

void InvocationService::set_sink(InvocationSink *sink) { deps_.sink = sink; }

void InvocationService::set_desensitize(bool enabled) {
  deps_.desensitize = enabled;
}

void InvocationService::set_ledger(RequestLedger *ledger) {
  ledger_ = ledger;
}

RequestLedger &InvocationService::ledger() {
  return ledger_ == nullptr ? owned_ledger_ : *ledger_;
}

std::int64_t InvocationService::now_ms() const {
  return deps_.clock == nullptr ? 0 : deps_.clock->now_ms();
}

std::string InvocationService::resolve_tool(const std::string &tool) const {
  if (deps_.catalog == nullptr) {
    return tool;
  }
  const std::string canonical = deps_.catalog->resolve_alias(tool);
  return canonical.empty() ? tool : canonical;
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
  if (deps_.desensitize) {
    result.payload = sanitize_text(result.payload);
    result.error_message = sanitize_text(result.error_message);
  }
  result.artifact =
      make_artifact(result.payload.empty() ? result.error_message
                                           : result.payload,
                    result.task_id.empty() ? request_id : result.task_id);
}

InvocationResult InvocationService::dispatch_normalized(
    const InvocationRequest &request) {
  const LedgerOwner owner = request.connection_id == 0
      ? LedgerOwner{}
      : LedgerOwner{request.connection_id, request.instance_id, request.generation};
  if (deps_.sink == nullptr) {
    return reject(request.request_id, gcp::ErrorCode::result_unknown,
                  "no dispatch sink", owner);
  }
  if (deps_.export_probe != nullptr && deps_.export_probe->exporting()) {
    return reject(request.request_id, gcp::ErrorCode::export_in_progress,
                  "export in progress", owner);
  }
  InvocationResult result = deps_.sink->dispatch(request);
  if (request.deferred && result.status == gcp::Status::pending &&
      !result.task_id.empty() && deps_.jobs != nullptr) {
    const TaskKey key{request.instance_id, request.generation, result.task_id};
    if (!deps_.jobs->exists(key)) {
      deps_.jobs->create(request.instance_id, request.generation,
                         result.task_id, 0, now_ms());
    }
  }
  finalize(result, request.request_id, owner);
  return result;
}

InvocationResult InvocationService::invoke(const InvocationRequest &request) {
  InvocationRequest normalized = request;
  normalized.params = normalize_params(request.params);
  normalized.tool = resolve_tool(request.tool);

  return dispatch_normalized(normalized);
}

InvocationResult InvocationService::cancel(const std::string &instance_id,
                                           std::int64_t generation,
                                           const std::string &task_id,
                                           const LedgerOwner &owner,
                                           const std::string &request_id) {
  const auto &id = request_id.empty() ? task_id : request_id;
  if (deps_.jobs == nullptr) {
    return reject(id, gcp::ErrorCode::task_not_found, "no job service", owner);
  }
  const TaskKey key{instance_id, generation, task_id};
  if (!deps_.jobs->exists(key) &&
      !deps_.jobs->exists({kDeferredTaskOwner, 0, task_id})) {
    return reject(id, gcp::ErrorCode::task_not_found, "task not found", owner);
  }
  if (deps_.jobs->stop_execution(key, now_ms())) {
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
