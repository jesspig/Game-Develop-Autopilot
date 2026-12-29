#include "platform/stdio.hpp"

#include <cstdio>

#include <fcntl.h>
#include <io.h>

namespace gda {
namespace cli {
namespace platform {

void configure_binary_stdio() {
  if (!_isatty(_fileno(stdout))) _setmode(_fileno(stdout), _O_BINARY);
  if (!_isatty(_fileno(stderr))) _setmode(_fileno(stderr), _O_BINARY);
}

}  // namespace platform
}  // namespace cli
}  // namespace gda
