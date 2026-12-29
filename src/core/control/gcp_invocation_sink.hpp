#pragma once

#include <atomic>
#include <algorithm>
#include <chrono>
#include <limits>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "core/command_queue.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "core/control/trace_service.hpp"
#include "composition/executor.hpp"
#include "core/export_guard.hpp"
#include "core/observability/operation_log.hpp"
#include "core/observability/sanitize_policy.hpp"
#include "core/transport/ipc_transport.hpp"
#include "core/transport/ipc_waiters.hpp"

namespace game_develop_autopilot {

class GcpInvocationSink final : public gda::control::InvocationSink {
public:
  using JsonValue = util::JsonValue;

  GcpInvocationSink(composition::Executor executor,
                    IpcWaiterSet *waiters, CommandQueue *queue,
                     gda::control::JobService *jobs,
                     std::function<void()> release_in_flight,
                     std::string instance_id,
                     std::function<void(const std::string &)> release_task = {})
      : executor_(std::move(executor)),
        waiters_(waiters),
        queue_(queue),
        jobs_(jobs),
        release_in_flight_(std::move(release_in_flight)),
        release_task_(std::move(release_task)),
        instance_id_(std::move(instance_id)) {}

  gda::control::InvocationResult
  dispatch(const gda::control::InvocationRequest &request) override {
    using Clock = std::chrono::steady_clock;
    const auto dispatch_start = Clock::now();
    const TraceIds trace_ids = parse_traceparent(request.traceparent);
    const auto elapsed = [](Clock::time_point start) {
      return static_cast<std::int64_t>(
          std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() -
                                                                start)
              .count());
    };
    const std::string event_request_id = request.request_id;
    const std::string event_trace_id = trace_ids.trace_id;
    const std::string event_span_id = trace_ids.span_id;
    const std::string event_cli_run_id = request.client_run_id;
    const std::string event_cli_project = request.client_project;
    const auto log_event = [event_request_id, event_trace_id, event_span_id,
                             event_cli_run_id, event_cli_project](
                               LogSeverity severity, const std::string &type,
                               const std::string &message, const std::string &task_id,
                               JsonValue data, std::int64_t duration_ms = -1) {
      OperationEvent event;
      event.severity = severity;
      event.category = OperationCategory::Operation;
      event.type = type;
      event.source = "control";
      event.message = message;
      event.request_id = event_request_id;
      event.task_id = task_id;
      event.trace_id = event_trace_id;
      event.span_id = event_span_id;
      event.cli_run_id = event_cli_run_id;
      event.cli_project = event_cli_project;
      if (duration_ms >= 0) {
        event.duration_ms = duration_ms;
      }
      event.data = std::move(data);
      OperationLog::instance().write(std::move(event));
    };
    gda::control::InvocationResult result;
    if (!executor_ || waiters_ == nullptr || queue_ == nullptr || jobs_ == nullptr) {
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = "GCP dispatch sink unavailable";
      JsonValue data(JsonValue::object_tag);
      data["stage"] = "sink_unavailable";
      data["error"] = result.error_message;
      log_event(LogSeverity::Error, "operation.failed",
                "operation failed: " + result.error_message, "", std::move(data), 0);
      return result;
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(
        std::clamp<std::int64_t>(request.deadline_ms, 1, std::numeric_limits<int>::max()));
    JsonValue program;
    try {
      program = JsonValue::Parse(request.program, util::DuplicateKeyPolicy::strict,
                                 util::ParseLimits{200000, 4194304, 64});
    } catch (const util::JsonError &) {
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = "invalid or oversized operation plan";
      JsonValue data(JsonValue::object_tag);
      data["stage"] = "parse";
      data["error"] = result.error_message;
      data["program_bytes"] = static_cast<std::int64_t>(request.program.size());
      data["deadline_ms"] = request.deadline_ms;
      data["connection_id"] = static_cast<std::int64_t>(request.connection_id);
      log_event(LogSeverity::Error, "operation.rejected",
                "operation plan rejected", "", std::move(data), elapsed(dispatch_start));
      return result;
    }
    JsonValue plan_data(JsonValue::object_tag);
    plan_data["program_bytes"] = static_cast<std::int64_t>(request.program.size());
    plan_data["deadline_ms"] = request.deadline_ms;
    plan_data["connection_id"] = static_cast<std::int64_t>(request.connection_id);
    plan_data["plan"] = summarize_plan(program);
    log_event(LogSeverity::Info, "operation.received",
              "operation plan received", "", plan_data);
    const std::string task_id = jobs_->make_task_id();
    jobs_->create(request.instance_id, request.generation, task_id, 0,
                  gda::control::SystemClock().now_ms(),
                  gda::control::TaskOwner{request.connection_id,
                                          request.client_run_id,
                                          request.client_project,
                                          request.request_id});
    const std::string instance_id = request.instance_id;
    const std::int64_t generation = request.generation;
    const gda::control::TaskKey key{instance_id, generation, task_id};
    auto execution = std::make_shared<CommandQueue::Execution>();
    if (!jobs_->bind_execution(key, *queue_, execution)) {
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = "task could not be registered";
      JsonValue data(JsonValue::object_tag);
      data["stage"] = "bind";
      data["error"] = result.error_message;
      log_event(LogSeverity::Error, "operation.failed", "operation failed: " +
                result.error_message, task_id, std::move(data), elapsed(dispatch_start));
      return result;
    }
    JsonValue accepted(JsonValue::object_tag);
    accepted["stage"] = "queued";
    accepted["plan"] = summarize_plan(program);
    log_event(LogSeverity::Info, "operation.accepted",
              "operation accepted", task_id, std::move(accepted));
    const std::uint64_t connection_id = request.connection_id;
    const std::string request_id = request.request_id;
    bool spawned = false;
    auto released = std::make_shared<std::atomic<bool>>(false);
    auto release_once = [release = release_in_flight_,
                         release_task = release_task_, released, task_id]() {
      if (!released->exchange(true, std::memory_order_acq_rel)) {
        if (release) {
          release();
        }
        if (release_task) {
          release_task(task_id);
        }
      }
    };
    OperationContext worker_context{request_id, task_id, trace_ids.trace_id,
                                    trace_ids.span_id, event_cli_run_id,
                                    event_cli_project};
    gda::gcp::GcpEnvelope error_request;
    error_request.id = request.request_id;
    error_request.instance_id = request.instance_id;
    error_request.method = "program.run";
    error_request.trace.traceparent = request.traceparent;
    error_request.client_run_id = request.client_run_id;
    error_request.client_project = request.client_project;
    error_request.deadline_ms = request.deadline_ms;
    auto on_exception = [jobs = jobs_, key, release_once, request_id, connection_id,
                         error_request, instance_id, worker_context,
                         dispatch_start, elapsed, log_event]() {
      release_once();
      if (!jobs->fail(key, gda::gcp::ErrorCode::result_unknown,
                      "GCP worker exception", gda::control::SystemClock().now_ms())) {
        return;
      }
      JsonValue data(JsonValue::object_tag);
      data["stage"] = "worker_exception";
      data["error"] = "GCP worker exception";
      log_event(LogSeverity::Error, "operation.failed",
                "operation failed: GCP worker exception",
                worker_context.task_id, std::move(data), elapsed(dispatch_start));
      const gda::gcp::GcpEnvelope envelope =
          GcpInvocationSink::worker_exception_envelope(
              error_request, worker_context.task_id, instance_id);
      std::string frame;
      if (gda::control::GcpDispatcher::encode(envelope, frame)) {
        if (!ipc_transport::ipc_transport_instance().queue_line(
                connection_id, std::move(frame))) {
          OperationLog::instance().log(
              LogSeverity::Error, OperationCategory::Transport,
              "IPC outbox overflow prevented sending the response for request " +
                  request_id);
        }
      }
    };
    try {
      spawned = waiters_->spawn(
          [program = std::make_shared<const JsonValue>(std::move(program)), jobs = jobs_,
           execute = executor_, queue = queue_, key, execution, deadline, release_once,
           worker_context, dispatch_start, elapsed, log_event](
              const auto &cancelled) {
            if (cancelled->load(std::memory_order_acquire) &&
                jobs->stop_execution(key, gda::control::SystemClock().now_ms())) {
              JsonValue data(JsonValue::object_tag);
              data["stage"] = "before_start";
              log_event(LogSeverity::Warning, "operation.cancelled",
                        "operation cancelled before start", worker_context.task_id,
                        std::move(data), elapsed(dispatch_start));
              release_once();
              return;
            }
            const std::int64_t queued_ms = elapsed(dispatch_start);
            JsonValue started_data(JsonValue::object_tag);
            started_data["queued_ms"] = queued_ms;
            log_event(LogSeverity::Info, "operation.started",
                      "operation started", worker_context.task_id,
                      std::move(started_data));
            JsonValue payload(JsonValue::object_tag);
            auto expired = std::make_shared<std::atomic<bool>>(false);
            try {
              auto submission = queue->submit_tracked(
                  [execute, program, deadline, expired, worker_context]() {
                    ScopedOperationContext scope(worker_context);
                    if (Clock::now() >= deadline) {
                      expired->store(true);
                      return JsonValue(JsonValue::Object{
                          {"ok", false},
                          {"error", "program expired before execution"}});
                    }
                    if (ExportGuard::is_exporting()) {
                      return JsonValue(JsonValue::Object{
                          {"ok", false}, {"error", "export in progress"}});
                    }
                    return execute(*program);
                  },
                  execution.get());
              bool deadline_expired = false;
              while (submission.future.wait_for(std::chrono::milliseconds(50)) !=
                     std::future_status::ready) {
                if (Clock::now() >= deadline) {
                  expired->store(true);
                  queue->cancel(*execution);
                  deadline_expired = true;
                  break;
                }
                if (cancelled->load(std::memory_order_acquire) &&
                    jobs->stop_execution(key, gda::control::SystemClock().now_ms())) {
                  JsonValue data(JsonValue::object_tag);
                  data["stage"] = "while_running";
                  log_event(LogSeverity::Warning, "operation.cancelled",
                            "operation cancelled", worker_context.task_id,
                            std::move(data), elapsed(dispatch_start));
                  release_once();
                  return;
                }
              }
              payload = deadline_expired
                            ? JsonValue(JsonValue::Object{
                                  {"ok", false},
                                  {"error", "program expired before execution"}})
                            : submission.future.get();
            } catch (const std::exception &error) {
              payload = JsonValue(JsonValue::object_tag);
              payload["error"] = JsonValue(std::string(error.what()));
              payload["code"] = JsonValue("internal_error");
            } catch (...) {
              payload = JsonValue(JsonValue::object_tag);
              payload["error"] = JsonValue("unexpected C++ exception");
              payload["code"] = JsonValue("internal_error");
            }
            if (expired->load()) {
              payload = JsonValue::Object{
                  {"ok", false}, {"error", "program expired before execution"}};
            } else if (sanitize_policy::enabled()) {
              payload = sanitize_policy::redact_sensitive_values(payload).value;
            }
            const auto *ok = payload.Find("ok");
            gda::control::InvocationResult final;
            if (!ok || !ok->IsBool() || !ok->GetBool()) {
              final.status = gda::gcp::Status::error;
              final.error = expired->load()
                                ? gda::gcp::ErrorCode::main_thread_timeout
                                : gda::gcp::ErrorCode::result_unknown;
              final.error_message = payload.Dump();
            } else {
              final.status = gda::gcp::Status::ok;
              final.payload = payload.Dump();
            }
            const auto now = gda::control::SystemClock().now_ms();
            const bool written = final.status == gda::gcp::Status::ok
                ? jobs->set_result(key, final.payload, now)
                : jobs->fail(key, final.error, final.error_message, now);
            JsonValue result_data(JsonValue::object_tag);
            result_data["stage"] = expired->load() ? "deadline" : "execution";
            result_data["queued_ms"] = queued_ms;
            result_data["total_ms"] = elapsed(dispatch_start);
            result_data["ledger_written"] = written;
            result_data["result"] = summarize_result(payload);
            if (expired->load()) {
              log_event(LogSeverity::Error, "operation.timeout",
                        "operation timed out", worker_context.task_id,
                        std::move(result_data), elapsed(dispatch_start));
            } else if (final.status == gda::gcp::Status::ok) {
              log_event(LogSeverity::Info, "operation.finished",
                        "operation finished", worker_context.task_id,
                        std::move(result_data), elapsed(dispatch_start));
            } else {
              log_event(LogSeverity::Error, "operation.failed",
                        "operation failed", worker_context.task_id,
                        std::move(result_data), elapsed(dispatch_start));
            }
            if (!written) {
              const auto record = jobs->get(key);
              if (record && !gda::gcp::is_terminal_task(record->state)) {
                throw std::logic_error("task rejected completion");
              }
            }
            release_once();
          },
          on_exception);
    } catch (...) {
      spawned = false;
    }
    if (!spawned) {
      const bool failed = jobs_->fail(key, gda::gcp::ErrorCode::result_unknown,
                                      "GCP waiter unavailable",
                                      gda::control::SystemClock().now_ms());
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = failed ? "GCP waiter unavailable" : "task no longer active";
      JsonValue data(JsonValue::object_tag);
      data["stage"] = "spawn";
      data["error"] = result.error_message;
      log_event(LogSeverity::Error, "operation.failed",
                "operation failed: " + result.error_message, task_id,
                std::move(data), elapsed(dispatch_start));
      return result;
    }
    result.status = gda::gcp::Status::pending;
    result.task_id = task_id;
    result.payload = "pending";
    return result;
  }

public:
  static gda::gcp::GcpEnvelope
  worker_exception_envelope(const gda::gcp::GcpEnvelope &request,
                            const std::string &task_id,
                            const std::string &instance_id) {
    gda::gcp::GcpEnvelope envelope;
    envelope.v = gda::gcp::kEnvelopeVersion;
    envelope.kind = gda::gcp::Kind::response;
    const std::string id = "r-" + request.id;
    envelope.id = id.size() <= gda::gcp::kMaxIdLength
                      ? id
                      : id.substr(0, gda::gcp::kMaxIdLength);
    envelope.instance_id =
        request.instance_id.empty() ? instance_id : request.instance_id;
    envelope.method = gda::gcp::is_known_method(request.method)
                          ? request.method
                          : std::string("program.run");
    envelope.trace = request.trace;
    if (!gda::gcp::valid_traceparent(envelope.trace.traceparent)) {
      envelope.trace.traceparent = gda::control::TraceService::make_traceparent(
          gda::control::TraceService::new_trace_id(),
          gda::control::TraceService::new_span_id());
    }
    envelope.deadline_ms = request.deadline_ms > 0
                               ? request.deadline_ms
                               : gda::gcp::kDefaultDeadlineMs;
    envelope.request_id = request.id.empty()
                              ? std::string("unknown")
                              : request.id.substr(0, gda::gcp::kMaxIdLength);
    envelope.client_run_id = request.client_run_id;
    envelope.client_project = request.client_project;
    envelope.status = gda::gcp::Status::error;
    envelope.error = gda::gcp::ErrorCode::result_unknown;
    envelope.error_message = "GCP worker exception";
    if (!task_id.empty()) {
      envelope.task_id = task_id;
    }
    return envelope;
  }

private:
  static JsonValue summarize_plan(const JsonValue &program) {
    JsonValue summary(JsonValue::object_tag);
    if (!program.IsObject()) {
      summary["valid"] = false;
      return summary;
    }
    const auto *steps = program.Find("steps");
    if (!steps || !steps->IsArray()) {
      return summary;
    }
    const auto &list = steps->GetArray();
    summary["step_count"] = static_cast<std::int64_t>(list.size());
    JsonValue array(JsonValue::array_tag);
    const std::size_t limit = std::min<std::size_t>(list.size(), 128);
    for (std::size_t index = 0; index < limit; ++index) {
      const JsonValue &step = list[index];
      JsonValue item(JsonValue::object_tag);
      item["index"] = static_cast<std::int64_t>(index + 1);
      if (step.IsObject()) {
        if (const auto *verb = step.Find("verb"); verb && verb->IsString()) {
          item["verb"] = *verb;
        }
        if (const auto *backend = step.Find("backend"); backend && backend->IsString()) {
          item["backend"] = *backend;
        }
        if (const auto *ref = step.Find("ref"); ref && ref->IsObject()) {
          if (const auto *dimension = ref->Find("dimension"); dimension && dimension->IsString()) {
            item["locator"] = *dimension;
          }
          if (const auto *target = ref->Find("value"); target && target->IsString()) {
            item["target"] = operation_truncate_utf8(target->GetString(), 256);
          }
        }
        if (const auto *member = step.Find("member"); member && member->IsObject()) {
          if (const auto *kind = member->Find("kind"); kind && kind->IsString()) {
            item["member_kind"] = *kind;
          }
          if (const auto *name = member->Find("name"); name && name->IsString()) {
            item["member_name"] = operation_truncate_utf8(name->GetString(), 128);
          }
        }
        if (const auto *confirm = step.Find("confirm"); confirm && confirm->IsBool()) {
          item["confirm"] = confirm->GetBool();
        }
        if (const auto *alias = step.Find("as"); alias && alias->IsString()) {
          item["alias"] = alias->GetString();
        }
        if (const auto *value = step.Find("value"); value && !value->IsNull()) {
          item["has_value"] = true;
          item["value_bytes"] = static_cast<std::int64_t>(value->MeasureDump().size);
        }
        if (const auto *args = step.Find("call_args"); args && !args->IsNull()) {
          item["has_call_args"] = true;
          item["args_bytes"] = static_cast<std::int64_t>(args->MeasureDump().size);
        }
      }
      array.PushBack(std::move(item));
    }
    summary["steps"] = std::move(array);
    if (list.size() > limit) {
      summary["steps_truncated"] = true;
    }
    return summary;
  }

  static JsonValue summarize_result(const JsonValue &payload) {
    JsonValue summary(JsonValue::object_tag);
    if (!payload.IsObject()) {
      summary["ok"] = false;
      return summary;
    }
    const auto *ok = payload.Find("ok");
    const bool success = ok && ok->IsBool() && ok->GetBool();
    summary["ok"] = success;
    summary["result_bytes"] = static_cast<std::int64_t>(payload.MeasureDump().size);
    if (const auto *error = payload.Find("error"); error && error->IsString()) {
      summary["error"] = operation_truncate_utf8(error->GetString(), 512);
    }
    if (const auto *code = payload.Find("code"); code && code->IsString()) {
      summary["error_code"] = code->GetString();
    }
    if (const auto *value = payload.Find("value"); value && !value->IsNull()) {
      summary["single_step"] = true;
      summary["value_bytes"] = static_cast<std::int64_t>(value->MeasureDump().size);
    }
    if (const auto *results = payload.Find("results"); results && results->IsArray()) {
      const auto &items = results->GetArray();
      summary["step_count"] = static_cast<std::int64_t>(items.size());
      JsonValue steps(JsonValue::array_tag);
      for (std::size_t index = 0; index < items.size(); ++index) {
        const JsonValue &item = items[index];
        JsonValue entry(JsonValue::object_tag);
        entry["index"] = static_cast<std::int64_t>(index + 1);
        if (item.IsObject()) {
          const auto *step_ok = item.Find("ok");
          const bool good = step_ok && step_ok->IsBool() && step_ok->GetBool();
          entry["ok"] = good;
          if (const auto *error = item.Find("error"); error && error->IsString()) {
            entry["error"] = operation_truncate_utf8(error->GetString(), 512);
          }
          if (const auto *code = item.Find("code"); code && code->IsString()) {
            entry["error_code"] = code->GetString();
          }
          if (const auto *value = item.Find("value"); value && !value->IsNull()) {
            entry["value_bytes"] =
                static_cast<std::int64_t>(value->MeasureDump().size);
          }
        }
        steps.PushBack(std::move(entry));
      }
      summary["results"] = std::move(steps);
    }
    return summary;
  }

  composition::Executor executor_;
  IpcWaiterSet *waiters_;
  CommandQueue *queue_;
  gda::control::JobService *jobs_;
  std::function<void()> release_in_flight_;
  std::function<void(const std::string &)> release_task_;
  std::string instance_id_;
};

} // namespace game_develop_autopilot
