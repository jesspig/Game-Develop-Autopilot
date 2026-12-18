#include "core/control/control_service.hpp"
#include "core/observability/sanitize_policy.hpp"

namespace gda {
namespace control {

ControlService::ControlService()
    : invocation_(InvocationDeps{&clock_, &export_probe_, nullptr, &jobs_,
                                 game_develop_autopilot::sanitize_policy::enabled()}) {
  events_.set_ledger(&ledger_);
  invocation_.set_ledger(&ledger_);
}

RequestLedger &ControlService::ledger() { return ledger_; }

const RequestLedger &ControlService::ledger() const { return ledger_; }

JobService &ControlService::jobs() { return jobs_; }

const JobService &ControlService::jobs() const { return jobs_; }

EventService &ControlService::events() { return events_; }

const EventService &ControlService::events() const { return events_; }

TraceService &ControlService::trace() { return trace_; }

const TraceService &ControlService::trace() const { return trace_; }

InvocationService &ControlService::invocation() { return invocation_; }

const InvocationService &ControlService::invocation() const {
  return invocation_;
}

} // namespace control
} // namespace gda
