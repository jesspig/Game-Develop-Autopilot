#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace backends {

struct BackendSpec {
  std::string_view name;
};

extern const std::string_view kDefaultBackend;
extern const std::string_view kBackendEnv;
extern const char* const kBackendNames[];
extern const std::size_t kBackendCount;

const BackendSpec* find_backend(std::string_view name);
bool supports(const BackendSpec& backend, std::string_view primitive, std::string_view ref_dimension);
model::JsonValue describe_json(const BackendSpec& backend);

}  // namespace backends
}  // namespace cli
}  // namespace gda
