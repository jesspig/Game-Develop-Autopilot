#include "backends/backend.hpp"

#include <algorithm>

namespace gda {
namespace cli {
namespace backends {

namespace {
const CapabilitySet kGodotCapabilities = {
    true, true, true, true, true, true, true, true, true,
    {
      "scene", "singleton"
    }};
const BackendSpec kGodotBackend = {"godot", kGodotCapabilities};

bool contains(const std::vector<std::string>& items, std::string_view value) {
  return std::find_if(items.begin(), items.end(), [value](const std::string& item) {
           return item == value;
         }) != items.end();
}
}  // namespace

const std::string_view kDefaultBackend = "godot";
const std::string_view kBackendEnv = "GDA_BACKEND";
const char* const kBackendNames[] = {"godot"};
const std::size_t kBackendCount = 1;

const BackendSpec* find_backend(std::string_view name) {
  if (name == "godot") return &kGodotBackend;
  return nullptr;
}

bool supports(const BackendSpec& backend, std::string_view primitive, std::string_view ref_dimension) {
  if (primitive == "call" && ref_dimension == "process") {
    return backend.capabilities.method_call;
  }
  if (!contains(backend.capabilities.ref_dimensions, ref_dimension) &&
      !(primitive == "resource" && ref_dimension == "resource")) {
    return false;
  }
  if (primitive == "get" || primitive == "set" || primitive == "list") return backend.capabilities.reflection;
  if (primitive == "call") return backend.capabilities.method_call;
  if (primitive == "signal") return backend.capabilities.signal;
  if (primitive == "tree") return backend.capabilities.tree;
  if (primitive == "resource") return backend.capabilities.resource;
  if (primitive == "file") return backend.capabilities.file;
  if (primitive == "exec") return backend.capabilities.exec;
  if (primitive == "txn") return backend.capabilities.transaction;
  if (primitive == "watch") return backend.capabilities.watch;
  return false;
}

model::JsonValue describe_json(const BackendSpec& backend) {
  model::JsonValue out = model::JsonValue::object();
  out.set("name", model::JsonValue::string(std::string(backend.name)));
  model::JsonValue dimensions = model::JsonValue::array();
  for (const std::string& item : backend.capabilities.ref_dimensions) dimensions.push(model::JsonValue::string(item));
  out.set("ref_dimensions", std::move(dimensions));
  return out;
}

}  // namespace backends
}  // namespace cli
}  // namespace gda
