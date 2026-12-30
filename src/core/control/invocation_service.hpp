#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <utility>

#include "core/control/request_ledger.hpp"
#include "core/control/control_types.hpp"
#include "core/control/job_service.hpp"
#include "core/control/project_operation_lock.hpp"
#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {

class Clock {
public:
  virtual ~Clock() = default;
  virtual std::int64_t now_ms() const = 0;
};

class FixedClock : public Clock {
public:
  explicit FixedClock(std::int64_t now_ms = 0);
  void set(std::int64_t now_ms);
  std::int64_t now_ms() const override;

private:
  std::int64_t now_ms_ = 0;
};

class ExportProbe {
public:
  virtual ~ExportProbe() = default;
  virtual bool exporting() const = 0;
};

class StaticExportProbe : public ExportProbe {
public:
  void set(bool exporting);
  bool exporting() const override;

private:
  bool exporting_ = false;
};

class SystemClock : public Clock {
public:
  std::int64_t now_ms() const override;
};

class ExportGuardProbe : public ExportProbe {
public:
  bool exporting() const override;
};

struct InvocationRequest {
  std::string request_id;
  std::string client_run_id;
  std::string client_project;
  std::string instance_id;
  std::int64_t generation = 0;
  std::string program;
  std::string traceparent;
  std::int64_t deadline_ms = 30000;
  bool deferred = false;
  std::uint64_t connection_id = 0;
};

struct InvocationResult {
  gcp::Status status = gcp::Status::ok;
  gcp::ErrorCode error = gcp::ErrorCode::none;
  std::string error_message;
  std::string payload;
  Artifact artifact;
  std::string task_id;
};

class InvocationSink {
public:
  virtual ~InvocationSink() = default;
  virtual InvocationResult dispatch(const InvocationRequest &request) = 0;
};

struct InvocationDeps {
  Clock *clock = nullptr;
  ExportProbe *export_probe = nullptr;
  InvocationSink *sink = nullptr;
  JobService *jobs = nullptr;
  bool desensitize = true;
  RequestLedger *ledger = nullptr;
  std::function<std::string()> project_root_provider;
};

class InvocationService {
public:
  explicit InvocationService(InvocationDeps deps = InvocationDeps());

  InvocationResult invoke(const InvocationRequest &request);
  InvocationResult cancel(const std::string &instance_id,
                          std::int64_t generation, const std::string &task_id,
                          const LedgerOwner &owner = {},
                          const std::string &request_id = {},
                          const TaskOwner &task_owner = {});

  void set_clock(Clock *clock);
  void set_export_probe(ExportProbe *probe);
  void set_sink(InvocationSink *sink);
  void set_project_root_provider(std::function<std::string()> provider);
  void set_desensitize(bool enabled);

  std::int64_t record_error(const std::string &request_id);
  std::int64_t consume_new_errors(const std::string &request_id);
  void clear_errors();

  void set_ledger(RequestLedger *ledger);
  RequestLedger &ledger();

  bool release_task(const std::string &task_id);
  ProjectOperationLock &project_lock();

 private:
  struct PendingLock {
    std::string project;
    std::string request_id;
  };
  InvocationDeps deps_snapshot() const;
  std::int64_t now_ms() const;
  InvocationResult reject(const std::string &request_id, gcp::ErrorCode code,
                          const std::string &message, const LedgerOwner &owner);
  void finalize(InvocationResult &result, const std::string &request_id,
                const LedgerOwner &owner);

  InvocationDeps deps_;
  RequestLedger *ledger_ = nullptr;
  RequestLedger owned_ledger_;
  ProjectOperationLock owned_project_lock_;
  mutable std::mutex deps_mutex_;
  std::mutex invoke_mutex_;
  std::mutex pending_locks_mutex_;
  std::map<std::string, PendingLock> pending_locks_;
};

} // namespace control
} // namespace gda
