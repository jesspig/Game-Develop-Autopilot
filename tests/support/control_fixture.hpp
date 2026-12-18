#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/control/invocation_service.hpp"
#include "core/protocol/gcp_envelope.hpp"

namespace gda {
namespace control {
namespace fixture {

class FakeSink : public InvocationSink {
public:
  InvocationResult result;
  InvocationRequest last;
  int calls = 0;

  InvocationResult dispatch(const InvocationRequest &request) override;
};

std::string traceparent(unsigned int seed = 11);

InvocationRequest make_request(const std::string &request_id,
                               const std::string &program,
                               const std::string &instance_id = "inst-1",
                               std::int64_t generation = 1);

} // namespace fixture
} // namespace control
} // namespace gda
