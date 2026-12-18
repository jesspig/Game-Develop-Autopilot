#pragma once

#include <atomic>
#include <algorithm>
#include <chrono>
#include <limits>
#include <functional>
#include <memory>
#include <utility>

#include "core/command_queue.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "composition/executor.hpp"
#include "core/export_guard.hpp"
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
                    std::string instance_id)
      : executor_(std::move(executor)),
        waiters_(waiters),
        queue_(queue),
        jobs_(jobs),
        release_in_flight_(std::move(release_in_flight)),
        instance_id_(std::move(instance_id)) {}

  gda::control::InvocationResult
  dispatch(const gda::control::InvocationRequest &request) override {
    gda::control::InvocationResult result;
    if (!executor_ || waiters_ == nullptr || queue_ == nullptr || jobs_ == nullptr) {
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = "GCP dispatch sink unavailable";
      return result;
    }
    using Clock = std::chrono::steady_clock;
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
      return result;
    }
    const std::string task_id = jobs_->make_task_id();
    jobs_->create(request.instance_id, request.generation, task_id, 0,
                  gda::control::SystemClock().now_ms());
    const std::string instance_id = request.instance_id;
    const std::int64_t generation = request.generation;
    const gda::control::TaskKey key{instance_id, generation, task_id};
    auto execution = std::make_shared<CommandQueue::Execution>();
    if (!jobs_->bind_execution(key, *queue_, execution)) {
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = "task could not be registered";
      return result;
    }
    const std::uint64_t connection_id = request.connection_id;
    const std::string request_id = request.request_id;
    bool spawned = false;
    auto released = std::make_shared<std::atomic<bool>>(false);
    auto release_once = [release = release_in_flight_, released]() {
      if (!released->exchange(true, std::memory_order_acq_rel) && release) {
        release();
      }
    };
    auto on_exception = [jobs = jobs_, key, release_once, request_id, connection_id]() {
      release_once();
      if (!jobs->fail(key, gda::gcp::ErrorCode::result_unknown,
                      "GCP worker exception", gda::control::SystemClock().now_ms())) {
        return;
      }
      gda::gcp::GcpEnvelope envelope;
      envelope.kind = gda::gcp::Kind::response;
      envelope.id = request_id;
      envelope.instance_id = key.instance_id;
      envelope.status = gda::gcp::Status::error;
      envelope.error = gda::gcp::ErrorCode::result_unknown;
      envelope.error_message = "GCP worker exception";
      envelope.request_id = request_id;
      std::string frame;
      if (gda::control::GcpDispatcher::encode(envelope, frame)) {
        ipc_transport::ipc_transport_instance().queue_line(connection_id,
                                                           std::move(frame));
      }
    };
    try {
      spawned = waiters_->spawn(
          [program = std::make_shared<const JsonValue>(std::move(program)), jobs = jobs_,
           execute = executor_, queue = queue_, key, execution, deadline, release_once](
              const auto &cancelled) {
            if (cancelled->load(std::memory_order_acquire) &&
                jobs->stop_execution(key, gda::control::SystemClock().now_ms())) {
              release_once();
              return;
            }
            JsonValue payload(JsonValue::object_tag);
            auto expired = std::make_shared<std::atomic<bool>>(false);
            try {
              auto submission = queue->submit_tracked([execute, program, deadline, expired]() {
                if (Clock::now() >= deadline) {
                  expired->store(true);
                  return JsonValue(JsonValue::Object{{"ok", false}, {"error", "program expired before execution"}});
                }
                if (ExportGuard::is_exporting()) {
                  return JsonValue(JsonValue::Object{{"ok", false}, {"error", "export in progress"}});
                }
                return execute(*program);
              }, execution.get());
              while (submission.future.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready) {
                if (Clock::now() >= deadline && queue->cancel(*execution)) {
                  expired->store(true);
                  break;
                }
                if (cancelled->load(std::memory_order_acquire) &&
                    jobs->stop_execution(key, gda::control::SystemClock().now_ms())) {
                  release_once();
                  return;
                }
              }
              payload = submission.future.get();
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
              payload = JsonValue::Object{{"ok", false}, {"error", "program expired before execution"}};
            } else if (sanitize_policy::enabled()) {
              payload = sanitize_policy::redact_sensitive_values(payload).value;
            }
            const auto *ok = payload.Find("ok");
            gda::control::InvocationResult final;
            if (!ok || !ok->IsBool() || !ok->GetBool()) {
              final.status = gda::gcp::Status::error;
              final.error = expired->load() ? gda::gcp::ErrorCode::main_thread_timeout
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
            if (!written) {
              const auto record = jobs->get(key);
              if (record && !gda::gcp::is_terminal_task(record->state)) {
                throw std::logic_error("task rejected completion");
              }
            }
            release_once();
          }, on_exception);
    } catch (...) {
      spawned = false;
    }
    if (!spawned) {
      const bool failed = jobs_->fail(key, gda::gcp::ErrorCode::result_unknown,
                                      "GCP waiter unavailable", gda::control::SystemClock().now_ms());
      result.status = gda::gcp::Status::error;
      result.error = gda::gcp::ErrorCode::result_unknown;
      result.error_message = failed ? "GCP waiter unavailable" : "task no longer active";
      return result;
    }
    result.status = gda::gcp::Status::pending;
    result.task_id = task_id;
    result.payload = "pending";
    return result;
  }

private:
  composition::Executor executor_;
  IpcWaiterSet *waiters_;
  CommandQueue *queue_;
  gda::control::JobService *jobs_;
  std::function<void()> release_in_flight_;
  std::string instance_id_;
};

} // namespace game_develop_autopilot