#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "model/json_value.hpp"

namespace gda {
namespace cli {
namespace backends {

struct CapabilitySet {
  bool reflection = false;
  bool method_call = false;
  bool signal = false;
  bool tree = false;
  bool resource = false;
  bool file = false;
  bool exec = false;
  bool transaction = false;
  bool watch = false;
  std::vector<std::string> ref_dimensions;
};

struct BackendSpec {
  std::string_view name;
  CapabilitySet capabilities;
};

constexpr std::string_view kDefaultBackend = "godot";
constexpr std::string_view kBackendEnv = "GDA_BACKEND";
const char* const kBackendNames[] = {"godot"};
constexpr std::size_t kBackendCount = 1;

const BackendSpec* find_backend(std::string_view name);
bool supports(const BackendSpec& backend, std::string_view primitive, std::string_view ref_dimension);
model::JsonValue describe_json(const BackendSpec& backend);

}  // namespace backends
}  // namespace cli
}  // namespace gda
