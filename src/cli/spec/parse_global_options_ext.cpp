#include "spec/parse_global_options_ext.hpp"

#include <cstdlib>

namespace gda {
namespace cli {
namespace spec {

bool backend_from_environment(std::string& out) {
  const char* value = std::getenv("GDA_BACKEND");
  if (value == nullptr || *value == '\0') return false;
  out = value;
  return true;
}

}  // namespace spec
}  // namespace cli
}  // namespace gda
