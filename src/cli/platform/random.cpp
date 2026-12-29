#include "platform/platform.hpp"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__)
#include <sys/random.h>
#elif defined(__linux__)
#include <cerrno>
#include <sys/random.h>
#else
#include <unistd.h>
#if defined(__has_include)
#if __has_include(<sys/random.h>)
#include <sys/random.h>
#define GDA_POSIX_GETENTROPY 1
#endif
#endif
#if !defined(GDA_POSIX_GETENTROPY)
#include <cerrno>
#include <fcntl.h>
#endif
#endif

namespace gda {
namespace cli {
namespace platform {

bool crypto_random_bytes(void* buffer, std::size_t size) {
#ifdef _WIN32
  auto* cursor = static_cast<unsigned char*>(buffer);
  while (size > 0) {
    const ULONG chunk = size > 256 ? 256 : static_cast<ULONG>(size);
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, cursor, chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
      return false;
    cursor += chunk;
    size -= chunk;
  }
  return true;
#elif defined(__APPLE__)
  unsigned char* cursor = static_cast<unsigned char*>(buffer);
  while (size > 0) {
    const std::size_t chunk = size > 256 ? 256 : size;
    if (getentropy(cursor, chunk) != 0) return false;
    cursor += chunk;
    size -= chunk;
  }
  return true;
#elif defined(__linux__)
  unsigned char* cursor = static_cast<unsigned char*>(buffer);
  while (size > 0) {
    const ssize_t taken = ::getrandom(cursor, size, 0);
    if (taken < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    if (taken == 0) return false;
    cursor += taken;
    size -= static_cast<std::size_t>(taken);
  }
  return true;
#else
#ifdef GDA_POSIX_GETENTROPY
  unsigned char* cursor = static_cast<unsigned char*>(buffer);
  while (size > 0) {
    const std::size_t chunk = size > 256 ? 256 : size;
    if (::getentropy(cursor, chunk) != 0) return false;
    cursor += chunk;
    size -= chunk;
  }
  return true;
#else
  const int fd = ::open("/dev/urandom", O_RDONLY);
  if (fd < 0) return false;
  unsigned char* cursor = static_cast<unsigned char*>(buffer);
  while (size > 0) {
    const ssize_t taken = ::read(fd, cursor, size);
    if (taken < 0) {
      if (errno == EINTR) continue;
      ::close(fd);
      return false;
    }
    if (taken == 0) {
      ::close(fd);
      return false;
    }
    cursor += taken;
    size -= static_cast<std::size_t>(taken);
  }
  ::close(fd);
  return true;
#endif
#endif
}

}  // namespace platform
}  // namespace cli
}  // namespace gda
