#include "support/control_fixture.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/control/invocation_service.hpp"
#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {
namespace fixture {

InvocationResult FakeSink::dispatch(const InvocationRequest &request) {
  ++calls;
  last = request;
  return result;
}


std::string traceparent(unsigned int seed) {
  static const char hex[] = "0123456789abcdef";
  unsigned int state = seed == 0 ? 1u : seed;
  std::string out = "00-";
  for (int index = 0; index < 32; ++index) {
    state = state * 1664525u + 1013904223u;
    out.push_back(hex[(state >> 28) & 0xFu]);
  }
  out.push_back('-');
  for (int index = 0; index < 16; ++index) {
    state = state * 1664525u + 1013904223u;
    out.push_back(hex[(state >> 28) & 0xFu]);
  }
  out += "-01";
  return out;
}

InvocationRequest make_request(const std::string &request_id,
                               const std::string &program,
                               const std::string &instance_id,
                               std::int64_t generation) {
  InvocationRequest request;
  request.request_id = request_id;
  request.instance_id = instance_id;
  request.generation = generation;
  request.program = program;
  request.traceparent = traceparent(11);
  request.deadline_ms = 30000;
  request.deferred = false;
  return request;
}

} // namespace fixture
} // namespace control
} // namespace gda
