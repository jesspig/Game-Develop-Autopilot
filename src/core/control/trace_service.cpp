#include "core/control/trace_service.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/control/control_types.hpp"
#include "core/protocol/gcp_envelope.hpp"
#include "core/transport/api_token.hpp"

namespace gda {
namespace control {
namespace {

std::string trace_hex_id(std::size_t width) {
  std::uint8_t buffer[16];
  if (!game_develop_autopilot::api_token::random_bytes(buffer, sizeof(buffer))) {
    return std::string();
  }
  return game_develop_autopilot::api_token::to_hex(buffer, sizeof(buffer))
      .substr(0, width);
}

} // namespace

std::string TraceService::new_trace_id() {
  return trace_hex_id(32);
}

std::string TraceService::new_span_id() {
  return trace_hex_id(16);
}

SpanContext TraceService::parse(const std::string &traceparent) {
  SpanContext context;
  if (!gcp::valid_traceparent(traceparent)) {
    return context;
  }
  context.traceparent = traceparent;
  context.trace_id = traceparent.substr(3, 32);
  context.span_id = traceparent.substr(36, 16);
  context.parent_span = context.span_id;
  context.flags = traceparent.substr(53, 2);
  return context;
}

std::string TraceService::make_traceparent(const std::string &trace_id,
                                           const std::string &span_id,
                                           const std::string &flags) {
  return "00-" + trace_id + "-" + span_id + "-" + flags;
}

SpanContext TraceService::begin(const std::string &incoming_traceparent,
                                const std::string &local_span_id) {
  SpanContext context = parse(incoming_traceparent);
  const std::string trace_id =
      context.trace_id.empty() ? new_trace_id() : context.trace_id;
  const std::string parent_span = context.span_id;
  const std::string span_id =
      local_span_id.empty() ? new_span_id() : local_span_id;
  const std::string flags = context.flags.empty() ? "01" : context.flags;
  context.trace_id = trace_id;
  context.parent_span = parent_span;
  context.span_id = span_id;
  context.flags = flags;
  context.traceparent = make_traceparent(trace_id, span_id, flags);
  stack_.push_back(context);
  return context;
}

bool TraceService::end(const std::string &span_id) {
  if (stack_.empty() || stack_.back().span_id != span_id) {
    return false;
  }
  stack_.pop_back();
  return true;
}

std::size_t TraceService::depth() const { return stack_.size(); }

std::vector<SpanContext> TraceService::stack() const { return stack_; }

SpanContext TraceService::current() const {
  return stack_.empty() ? SpanContext() : stack_.back();
}

void TraceService::clear() { stack_.clear(); }

} // namespace control
} // namespace gda
