#include "server_context.hpp"
#include "config.hpp"
#include "core/observability/operation_log.hpp"
#include "plugin_config.hpp"
#include <version.hpp>
#include <cstdlib>
#include <chrono>
#include <cctype>
#include <functional>
#include <atomic>
#include <exception>
#include <map>
#include <string_view>
#include <utility>
#include <vector>
#include <filesystem>
#include <memory>

#include "core/control/control_service.hpp"
#include "core/control/gcp_dispatcher.hpp"
#include "core/export_guard.hpp"
#include "core/control/gcp_invocation_sink.hpp"
#include "core/control/invocation_service.hpp"
#include "core/control/log_stream.hpp"
#include "core/control/trace_service.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "core/server_error_response.hpp"
#include "util/json_value.hpp"
#include "core/transport/api_token.hpp"
#include "core/path_util.hpp"
#include "core/transport/ipc_endpoint.hpp"
#include "core/transport/ipc_framing.hpp"
#include "core/transport/ipc_transport.hpp"
#include "core/transport/ipc_waiters.hpp"
#include "core/storage/project_store.hpp"
#include "core/storage/storage_paths.hpp"
#include "core/storage/instance_guard.hpp"
#include "core/storage/instance_registry.hpp"
#include "core/transport/port_recovery.hpp"
#include "util/api_host_context.hpp"

namespace game_develop_autopilot {

namespace {

using JsonValue = game_develop_autopilot::util::JsonValue;

bool is_loopback_host(std::string_view host) {
  return host == "127.0.0.1" || host == "::1" || host == "[::1]";
}

ServerContext *g_server_context_instance = nullptr;

void cleanup_stale_instance_records() {
  const int current_pid = util::api_host_process_id();
  const std::string project_path = util::api_host_project_root();
  for (const InstanceRecord &record : InstanceRegistry::list_all(project_path)) {
    if (record.pid == current_pid || record.instance_id.empty()) {
      continue;
    }
    if (process_is_alive(record.pid)) {
      continue;
    }
    port_recovery::remove_owned_socket(record.endpoints.ipc);
    InstanceRegistry::remove(record.instance_id, project_path);
  }
}

int64_t now_epoch_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

} // namespace

ServerContext *ServerContext::instance() { return g_server_context_instance; }

bool ServerContext::legacy_transport_env_set() {
  return std::getenv("GDA_PORT") != nullptr ||
         std::getenv("GDA_HOST") != nullptr;
}

std::string ServerContext::legacy_transport_env_refusal() {
  util::JsonValue::Object error;
  error["code"] = "transport_env_refused";
  error["message"] =
      "GDA_PORT and GDA_HOST are no longer supported; "
      "remove both variables and let the plugin select a loopback IPC endpoint";
  error["retryable"] = false;
  return util::JsonValue(std::move(error)).Dump();
}

ServerContext::ServerContext(CommandQueue &queue) : queue_(queue) {
  port_ = GDA_DEFAULT_PORT;
  host_ = "127.0.0.1";
  legacy_transport_env_refused_ = legacy_transport_env_set();
  if (legacy_transport_env_refused_) {
    last_error_ = legacy_transport_env_refusal();
  }
  g_server_context_instance = this;
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Transport,
                            "IPC control plane configuration loaded");
}

ServerContext::~ServerContext() {
  if (g_server_context_instance == this) {
    g_server_context_instance = nullptr;
  }
  if (running_ || gcp_dispatcher_) {
    stop();
  }
}

bool ServerContext::start() {
  if (running_) {
    return true;
  }
  std::string endpoint = host_ + ":" + std::to_string(port_);
  last_error_.clear();
  if (legacy_transport_env_refused_) {
    last_error_ = legacy_transport_env_refusal();
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::Transport,
                              "IPC control plane start rejected: " +
                                  last_error_);
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::Transport,
        "IPC control plane start rejected",
        "endpoint=" + endpoint + " msg=" + last_error_);
    return false;
  }
  if (ProjectStore::install_state(util::api_host_project_root()) == InstallScopeState::kInvalid) {
    last_error_ = "invalid GDA project installation marker: .gda/install.json";
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System, last_error_);
    return false;
  }
  try {
    if (!is_loopback_host(host_)) {
      last_error_ = "refusing non-loopback listen address '" + host_ +
                    "': remote listening requires application authentication";
      OperationLog::instance().log(LogSeverity::Error, OperationCategory::Transport,
                                "IPC control plane start rejected: " +
                                    last_error_);
      OperationLog::instance().log_detailed(
          LogSeverity::Error, OperationCategory::Transport,
          "IPC control plane start rejected",
          "endpoint=" + endpoint + " msg=" + last_error_);
      return false;
    }

    const auto reject_start = [this, &endpoint](const std::string &reason) {
      last_error_ = reason;
      OperationLog::instance().log(LogSeverity::Error, OperationCategory::Transport,
                                "IPC control plane start rejected: " +
                                    last_error_);
      OperationLog::instance().log_detailed(
          LogSeverity::Error, OperationCategory::Transport,
          "IPC control plane start rejected",
          "endpoint=" + endpoint + " msg=" + last_error_);
      return false;
    };

    std::string limits_error;
    if (!ipc_transport::load_admission_limits(
            ipc_transport::kMaxUnauthenticatedConnections,
            ipc_transport::kIpcHandshakeTimeout,
            ipc_transport::kMaxAuthFailuresPerConnection,
            ipc_transport::kAuthFailureBackoff, limits_error)) {
      return reject_start("IPC admission limits rejected: " + limits_error);
    }
    if (!ipc_framing::load_frame_limits(
            ipc_framing::kMaxUnauthenticatedFrameBytes,
            ipc_framing::kMaxFrameBytes, limits_error)) {
      return reject_start("IPC frame limits rejected: " + limits_error);
    }

    if (!instance_started_ && !InstanceGuard::multi_instance_allowed()) {
      const InstanceConflict conflict = InstanceGuard::detect(
          util::api_host_project_root(), util::api_host_process_id());
      if (conflict.conflict) {
        last_error_ = InstanceGuard::conflict_message(conflict);
        OperationLog::instance().log(LogSeverity::Error, OperationCategory::Transport,
                                  "IPC control plane start rejected: " +
                                      last_error_);
        OperationLog::instance().log_detailed(
            LogSeverity::Error, OperationCategory::Transport,
            "IPC control plane start rejected", "endpoint=" + endpoint +
                                                       " msg=" + last_error_);
        return false;
      }
    }

    endpoint = host_ + ":" + std::to_string(port_);
    ipc_token_ = api_token::generate_token();
    if (ipc_token_.empty()) {
      return reject_start("IPC token generation failed");
    }
    if (!ipc_token_.empty()) {
#ifdef _WIN32
      std::string ipc_error;
      if (ipc_transport::ipc_transport_instance().listen_tcp(
              "127.0.0.1", 0, ipc_token_, ipc_error)) {
        port_ = ipc_transport::ipc_transport_instance().port();
        host_ = ipc_transport::ipc_transport_instance().host();
        OperationLog::instance().log(
            LogSeverity::Info, OperationCategory::Transport,
            "IPC transport listening on tcp " + host_ + ":" + std::to_string(port_));
      } else {
        return reject_start("IPC transport unavailable: " + ipc_error);
      }
#else
      const std::string project_root = util::api_host_project_root();
      std::string project_name;
      const std::size_t slash = project_root.find_last_of("/\\");
      if (slash != std::string::npos && slash + 1 < project_root.size()) {
        project_name = project_root.substr(slash + 1);
      }
      const std::filesystem::path run_dir =
          std::filesystem::path(ProjectStore::root_dir_for_project(project_root)) / "run";
      const std::filesystem::path fallback_dir = run_dir;
      std::error_code ec;
      std::filesystem::create_directories(run_dir, ec);
      if (ec) {
        return reject_start("IPC run directory creation failed: " +
                            ec.message());
      }
      const std::string socket_path = ipc_endpoint::derive_socket_path(
          project_name, project_root, run_dir.string(), fallback_dir.string(),
          util::api_host_process_id(), ipc_endpoint::generate_socket_suffix());
      std::filesystem::create_directories(
          std::filesystem::path(socket_path).parent_path(), ec);
      if (ec) {
        return reject_start("IPC socket directory creation failed: " +
                            ec.message());
      }
      std::string ipc_error;
      if (ipc_transport::ipc_transport_instance().listen_unix(
              socket_path, ipc_token_, ipc_error)) {
        OperationLog::instance().log(LogSeverity::Info, OperationCategory::Transport,
                                  "IPC transport listening: " + socket_path);
      } else {
        return reject_start("IPC transport unavailable: " + ipc_error);
      }
#endif
    }

    ipc_waiters_.open();
    gcp_instance_id_ =
        "gda-gcp-" + std::to_string(util::api_host_process_id());
    gcp_control_ = std::make_unique<gda::control::ControlService>();
    auto *release_control = gcp_control_.get();
    gcp_sink_ = std::make_unique<GcpInvocationSink>(
        executor_, &ipc_waiters_, &queue_, &gcp_control_->jobs(),
        []() {
          ipc_transport::ipc_transport_instance().release_in_flight();
        },
        gcp_instance_id_,
        [release_control](const std::string &task_id) {
          if (release_control != nullptr) {
            release_control->invocation().release_task(task_id);
          }
        });
    const std::string logs_root =
        std::filesystem::path(ProjectStore::root_dir_for_project(
            util::api_host_project_root())).append("logs").string();
    log_stream_ = std::make_unique<gda::control::LogStream>(logs_root);
    gcp_dispatcher_ = std::make_unique<gda::control::GcpDispatcher>(
        *gcp_control_, gcp_instance_id_, gcp_sink_.get());
    gcp_dispatcher_->set_log_stream(log_stream_.get());
    ipc_transport::ipc_transport_instance().set_connection_close_handler(
        [this](std::uint64_t connection_id) {
          if (gcp_dispatcher_ != nullptr) {
            gcp_dispatcher_->close_connection(connection_id);
          }
        });

    const auto queue_protocol_error = [this](const JsonValue &doc,
                                             std::uint64_t connection_id,
                                             const std::string &message) {
      const std::string traceparent =
          gda::control::TraceService::make_traceparent(
              gda::control::TraceService::new_trace_id(),
              gda::control::TraceService::new_span_id());
      const gda::gcp::GcpEnvelope envelope = server_error_response::build(
          doc, gcp_instance_id_, gda::gcp::ErrorCode::result_unknown, message,
          traceparent, "gcp-protocol-error");
      std::string frame;
      if (gda::control::GcpDispatcher::encode(envelope, frame)) {
        ipc_transport::ipc_transport_instance().queue_line(connection_id,
                                                           std::move(frame));
      }
    };

    ipc_transport::ipc_transport_instance().set_line_handler(
        [this, queue_protocol_error](std::uint64_t connection_id,
                                     const std::string &line) {
          auto &ipc = ipc_transport::ipc_transport_instance();
          JsonValue doc;
          try {
            doc = JsonValue::Parse(
                line, game_develop_autopilot::util::DuplicateKeyPolicy::strict,
                ipc_transport::ipc_parse_limits());
          } catch (...) {
            queue_protocol_error(JsonValue(JsonValue::object_tag), connection_id,
                                 "message parse failed");
            return;
          }
          if (gcp_dispatcher_ == nullptr ||
              !gda::control::GcpDispatcher::looks_like_gcp(doc)) {
            queue_protocol_error(doc, connection_id,
                                 "only GCP frames are supported");
            return;
          }
          if (!ipc.acquire_in_flight()) {
            const std::string traceparent =
                gda::control::TraceService::make_traceparent(
                    gda::control::TraceService::new_trace_id(),
                    gda::control::TraceService::new_span_id());
            const gda::gcp::GcpEnvelope envelope = server_error_response::build(
                doc, gcp_instance_id_, gda::gcp::ErrorCode::backpressure_exceeded,
                "too many in-flight IPC requests", traceparent, "unknown");
            std::string frame;
            if (gda::control::GcpDispatcher::encode(envelope, frame)) {
              ipc.queue_line(connection_id, std::move(frame));
            }
            return;
          }
          const gda::control::DispatchResult result =
              gcp_dispatcher_->handle_frame(connection_id, doc);
          if (!result.response_text.empty()) {
            ipc.queue_line(connection_id, result.response_text);
          }
          for (const gda::control::OutboxEntry &event :
               gcp_dispatcher_->drain_events()) {
            ipc.queue_line(event.connection_id, event.frame);
          }
          if (result.state != gda::control::DispatchState::awaiting) {
            ipc.release_in_flight();
          }
        });

    if (!InstanceGuard::multi_instance_allowed()) {
      cleanup_stale_instance_records();
    }
    port_recovery::cleanup_stale_for_start(util::api_host_project_root(),
                                           util::api_host_process_id());
    if (!write_instance_record()) {
      rollback_start();
      return reject_start("instance registry write failed");
    }
    if (!InstanceGuard::multi_instance_allowed()) {
      const InstanceConflict post_conflict = InstanceGuard::detect(
          util::api_host_project_root(), util::api_host_process_id());
      if (post_conflict.conflict) {
        const std::string message =
            InstanceGuard::conflict_message(post_conflict);
        rollback_start();
        return reject_start(message);
      }
    }

    running_ = true;
    instance_started_ = true;
    if (gcp_dispatcher_ != nullptr && !instance_id_.empty()) {
      gcp_instance_id_ = instance_id_;
      gcp_dispatcher_->set_instance_id(instance_id_);
    }

    OperationLog::instance().log(LogSeverity::Info, OperationCategory::Transport,
                              "IPC control plane started on " + host_ +
                                  ":" + std::to_string(port_));
    return true;
  } catch (const std::exception &e) {
    last_error_ = "transport start failed: " + std::string(typeid(e).name()) +
                  ": " + std::string(e.what());
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::Transport,
                              "IPC control plane start failed: " +
                                  last_error_);
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::Transport,
        "IPC control plane start failed",
        "endpoint=" + endpoint + " msg=" + last_error_);
    rollback_start();
    return false;
  } catch (...) {
    std::string detail = "non-std exception";
    try {
      std::rethrow_exception(std::current_exception());
    } catch (const std::exception &e) {
      detail = std::string(typeid(e).name()) + ": " + std::string(e.what());
    } catch (...) {
    }
    last_error_ = "transport start failed: " + detail;
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::Transport,
                              "IPC control plane start failed: " +
                                  last_error_);
    OperationLog::instance().log_detailed(
        LogSeverity::Error, OperationCategory::Transport,
        "IPC control plane start failed",
        "endpoint=" + endpoint + " msg=" + last_error_);
    rollback_start();
    return false;
  }
}

void ServerContext::rollback_start() {
  running_ = false;
  ipc_transport::ipc_transport_instance().set_connection_close_handler({});
  ipc_waiters_.cancel();
  ipc_transport::ipc_transport_instance().stop();
  ipc_waiters_.join();
  gcp_dispatcher_.reset();
  log_stream_.reset();
  gcp_sink_.reset();
  gcp_control_.reset();
  remove_instance_record();
  ipc_token_.clear();
}

bool ServerContext::write_instance_record() {
  const std::string project_path = util::api_host_project_root();
  const int pid = util::api_host_process_id();
  const int64_t started_at = now_epoch_ms();
  InstanceRecord record;
  record.instance_id = "gda-" + ProjectStore::project_path_hash(project_path) +
                        "-" + std::to_string(pid) + "-" +
                        std::to_string(started_at);
  record.pid = pid;
  record.project_path = project_path;
  if (ipc_transport::ipc_transport_instance().is_listening()) {
    auto &ipc = ipc_transport::ipc_transport_instance();
    record.endpoints.ipc.kind = ipc.kind();
    record.endpoints.ipc.path = ipc.bound_path();
    record.endpoints.ipc.host = ipc.host();
    record.endpoints.ipc.port = ipc.port();
    record.endpoints.ipc.token = ipc_token_;
    record.endpoints.ipc.protocol = "gcp-native";
    record.endpoints.ipc.framing = "length-prefixed-json";
    record.endpoints.ipc.auth = "token";
    record.endpoints.ipc.version = 1;
    record.endpoints.ipc.dev = ipc.bound_dev();
    record.endpoints.ipc.ino = ipc.bound_ino();
    record.endpoints.ipc.pid = pid;
    record.endpoints.ipc.created_at = started_at;
    record.endpoints.ipc.present = true;
  }
  record.gda_home = ProjectStore::root_dir_for_project(project_path);
  record.started_at = started_at;
  record.version = GDA_VERSION;
  if (!InstanceRegistry::write(record)) {
    OperationLog::instance().log(LogSeverity::Error, OperationCategory::System,
                              "Instance registry write failed for instance " +
                                  record.instance_id);
    return false;
  }
  instance_id_ = record.instance_id;
  return true;
}

void ServerContext::remove_instance_record() {
  if (instance_id_.empty()) {
    return;
  }
  if (!InstanceRegistry::remove(instance_id_, util::api_host_project_root())) {
    OperationLog::instance().log(LogSeverity::Warning, OperationCategory::System,
                              "Instance registry entry removal failed: " +
                                  instance_id_);
  }
  instance_id_.clear();
}

void ServerContext::configure_action_catalog(
    std::string catalog_json,
    std::function<int(const JsonValue &, bool, std::string &)> gate) {
  if (gcp_dispatcher_ == nullptr) return;
  gcp_dispatcher_->set_catalog_provider([catalog_json = std::move(catalog_json)]() {
    return catalog_json;
  });
  gcp_dispatcher_->set_action_gate(std::move(gate));
  gcp_dispatcher_->set_export_check([]() { return ExportGuard::is_exporting(); });
}

void ServerContext::stop() {
  ipc_transport::ipc_transport_instance().set_connection_close_handler({});
  ipc_waiters_.cancel();
  ipc_transport::ipc_transport_instance().stop();
  if (!running_ && !gcp_dispatcher_) {
    ipc_waiters_.join();
    gcp_dispatcher_.reset();
    gcp_sink_.reset();
    gcp_control_.reset();
    ipc_token_.clear();
    return;
  }
  running_ = false;
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Transport,
                            "IPC control plane stopping");
  ipc_waiters_.join();
  gcp_dispatcher_.reset();
  log_stream_.reset();
  gcp_sink_.reset();
  gcp_control_.reset();
  remove_instance_record();
  ipc_token_.clear();
  OperationLog::instance().log(LogSeverity::Info, OperationCategory::Transport,
                            "IPC control plane stopped");
}

void ServerContext::pump() {
  auto &ipc = ipc_transport::ipc_transport_instance();
  ipc.pump();
  if (!running_ || gcp_dispatcher_ == nullptr || log_stream_ == nullptr ||
      log_stream_->subscription_count() == 0) {
    return;
  }
  const std::int64_t now_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count();
  const std::vector<gda::control::LogStreamItem> items =
      log_stream_->poll(now_ms);
  for (const gda::control::LogStreamItem &item : items) {
    JsonValue payload(JsonValue::object_tag);
    payload["source"] = JsonValue(item.source);
    payload["segment"] = JsonValue(item.segment);
    payload["offset"] = JsonValue(static_cast<std::int64_t>(item.offset));
    payload["seq"] = JsonValue(static_cast<std::int64_t>(item.seq));
    payload["severity"] = JsonValue(item.severity);
    payload["type"] = JsonValue(item.type);
    payload["ts"] = JsonValue(item.ts);
    payload["message"] = JsonValue(item.message);
    payload["request_id"] = JsonValue(item.request_id);
    payload["line"] = JsonValue(item.line);
    payload["redacted"] = JsonValue(item.redacted);
    payload["dropped"] = JsonValue(static_cast<std::int64_t>(item.dropped));
    gda::gcp::GcpEnvelope event;
    event.v = gda::gcp::kEnvelopeVersion;
    event.kind = gda::gcp::Kind::event;
    event.id = "log-" + std::to_string(item.seq);
    event.instance_id = gcp_instance_id_;
    event.seq = item.seq;
    event.event_type = "log.line";
    event.params.push_back(gda::gcp::Param{"result", payload.Dump()});
    event.trace.traceparent = gda::control::TraceService::make_traceparent(
        gda::control::TraceService::new_trace_id(),
        gda::control::TraceService::new_span_id());
    if (!gcp_dispatcher_->enqueue_event(event, item.connection_id)) {
      OperationLog::instance().log(
          LogSeverity::Warning, OperationCategory::Transport,
          "log stream event dropped: outbox limit reached");
      break;
    }
  }
  for (const gda::control::OutboxEntry &entry :
       gcp_dispatcher_->drain_events()) {
    ipc.queue_line(entry.connection_id, entry.frame);
  }
}

int ServerContext::get_port() const { return port_; }

const std::string &ServerContext::get_host() const { return host_; }

bool ServerContext::is_running() const { return running_; }

} // namespace game_develop_autopilot
